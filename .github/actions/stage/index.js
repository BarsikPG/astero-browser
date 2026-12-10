const core = require('@actions/core');
const io = require('@actions/io');
const exec = require('@actions/exec');
const {DefaultArtifactClient} = require('@actions/artifact');
const glob = require('@actions/glob');

const fs = require('fs');
const path = require('path');
const os = require('os');

const MULTIPART_VOLUME_ARG = '-v4500m';
const CHECKPOINT_RETENTION_DAYS = 14;
const MAX_UPLOAD_ATTEMPTS = 5;

function getScratchDir() {
    if (fs.existsSync('D:\\')) {
        return 'D:\\astero-checkpoint';
    }
    return 'C:\\helium-windows\\checkpoint-tmp';
}

function escapeRegex(value) {
    return value.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
}

function selectCheckpointFromArtifacts(artifacts, archTag) {
    const active = (artifacts || []).filter(a => a && !a.expired);
    const partPattern = new RegExp(
        `^build-checkpoint-${escapeRegex(archTag)}-part(\\d+)-of-(\\d+)$`
    );

    const groups = new Map();
    for (const item of active) {
        const match = partPattern.exec(item.name || '');
        if (!match) {
            continue;
        }
        const partNum = Number(match[1]);
        const total = Number(match[2]);
        const runId = item.workflow_run && item.workflow_run.id
            ? String(item.workflow_run.id)
            : 'explicit';
        const groupKey = `${runId}:${total}`;

        if (!groups.has(groupKey)) {
            groups.set(groupKey, {
                runId: runId === 'explicit' ? '' : runId,
                total,
                parts: new Map(),
                createdAt: 0,
            });
        }
        const group = groups.get(groupKey);
        const ts = Date.parse(item.created_at || '') || 0;
        if (ts > group.createdAt) {
            group.createdAt = ts;
        }
        if (partNum >= 1 && partNum <= total && !group.parts.has(partNum)) {
            group.parts.set(partNum, item.name);
        }
    }

    const completeGroups = [];
    for (const group of groups.values()) {
        if (group.total < 1 || group.parts.size !== group.total) {
            continue;
        }
        const orderedParts = [];
        let missing = false;
        for (let i = 1; i <= group.total; ++i) {
            if (!group.parts.has(i)) {
                missing = true;
                break;
            }
            orderedParts.push(group.parts.get(i));
        }
        if (!missing) {
            completeGroups.push({
                type: 'multipart',
                runId: group.runId,
                parts: orderedParts,
                createdAt: group.createdAt,
            });
        }
    }

    completeGroups.sort((a, b) => b.createdAt - a.createdAt);
    if (completeGroups.length > 0) {
        const best = completeGroups[0];
        return {type: 'multipart', runId: best.runId, parts: best.parts};
    }

    const legacyName = `build-artifact-${archTag}`;
    const legacyCandidates = active
        .filter(a => a.name === legacyName && a.workflow_run && a.workflow_run.id)
        .sort((a, b) => (Date.parse(b.created_at || '') || 0) - (Date.parse(a.created_at || '') || 0));

    if (legacyCandidates.length > 0) {
        const bestLegacy = legacyCandidates[0];
        return {
            type: 'legacy',
            runId: String(bestLegacy.workflow_run.id),
            name: legacyName,
        };
    }

    return null;
}

async function resolveResumeCheckpoint(resumeInput, repo, archTag) {
    const trimmed = (resumeInput || '').trim();
    const lowered = trimmed.toLowerCase();
    if (!trimmed || lowered === 'none' || lowered === 'fresh') {
        return null;
    }

    const endpoint = lowered === 'auto'
        ? `repos/${repo}/actions/artifacts?per_page=100`
        : `repos/${repo}/actions/runs/${trimmed}/artifacts?per_page=100`;

    const {exitCode, stdout, stderr} = await exec.getExecOutput('gh', ['api', endpoint], {
        ignoreReturnCode: true,
    });
    if (exitCode !== 0) {
        if (lowered === 'auto') {
            core.warning(`Could not query artifacts for auto-resume (${stderr.trim()}); starting fresh build.`);
            return null;
        }
        throw new Error(`Failed to query artifacts for run ${trimmed}: ${stderr.trim()}`);
    }

    const parsed = JSON.parse(stdout || '{}');
    const selected = selectCheckpointFromArtifacts(parsed.artifacts || [], archTag);
    if (!selected) {
        if (lowered === 'auto') {
            console.log('No non-expired warm checkpoint found for auto-resume; starting fresh build.');
            return null;
        }
        throw new Error(`No non-expired checkpoint artifact found on run ${trimmed}.`);
    }

    if (!selected.runId && lowered !== 'auto') {
        selected.runId = trimmed;
    }
    return selected;
}

function flattenPartVolumes(scratchDir, partName) {
    const subDir = path.join(scratchDir, partName);
    if (!fs.existsSync(subDir) || !fs.statSync(subDir).isDirectory()) {
        return;
    }
    for (const entry of fs.readdirSync(subDir)) {
        if (entry.startsWith('checkpoint.zip.')) {
            const srcFile = path.join(subDir, entry);
            const dstFile = path.join(scratchDir, entry);
            if (!fs.existsSync(dstFile)) {
                fs.renameSync(srcFile, dstFile);
            }
        }
    }
}

async function downloadAndExtractCheckpoint(checkpoint, repo) {
    const scratchDir = getScratchDir();
    const buildDir = 'C:\\helium-windows\\build';
    await io.rmRF(scratchDir);
    await io.mkdirP(scratchDir);
    await io.mkdirP(buildDir);

    try {
        if (checkpoint.type === 'multipart') {
            console.log(
                `Downloading ${checkpoint.parts.length}-part 100% warm checkpoint from run ${checkpoint.runId}...`
            );
            for (const partName of checkpoint.parts) {
                await exec.exec('gh', [
                    'run', 'download', checkpoint.runId,
                    '--repo', repo,
                    '--name', partName,
                    '--dir', scratchDir,
                ]);
                flattenPartVolumes(scratchDir, partName);
            }
            const firstVolume = path.join(scratchDir, 'checkpoint.zip.001');
            if (!fs.existsSync(firstVolume)) {
                throw new Error(`Downloaded multi-part checkpoint did not contain ${firstVolume}`);
            }
            await exec.exec('7z', ['x', firstVolume, `-o${buildDir}`, '-y']);
        } else {
            console.log(
                `Downloading legacy checkpoint '${checkpoint.name}' from run ${checkpoint.runId}...`
            );
            await exec.exec('gh', [
                'run', 'download', checkpoint.runId,
                '--repo', repo,
                '--name', checkpoint.name,
                '--dir', scratchDir,
            ]);
            let zipFile = path.join(scratchDir, 'artifacts.zip');
            if (!fs.existsSync(zipFile)) {
                const nested = path.join(scratchDir, checkpoint.name, 'artifacts.zip');
                if (fs.existsSync(nested)) {
                    zipFile = nested;
                } else {
                    throw new Error(
                        `Artifact '${checkpoint.name}' from run ${checkpoint.runId} did not contain artifacts.zip`
                    );
                }
            }
            await exec.exec('7z', ['x', zipFile, `-o${buildDir}`, '-y']);
        }
    } finally {
        await io.rmRF(scratchDir);
    }

    await exec.exec('python', ['scripts\\refresh_resumed_ui.py'], {
        cwd: 'C:\\helium-windows',
    });
}

async function uploadArtifactWithRetry(artifact, artifactName, files, rootDir, options) {
    for (let attempt = 1; attempt <= MAX_UPLOAD_ATTEMPTS; ++attempt) {
        try {
            await artifact.deleteArtifact(artifactName);
        } catch (e) {
            // ignored
        }
        try {
            await artifact.uploadArtifact(artifactName, files, rootDir, options);
            return;
        } catch (e) {
            console.error(`Upload artifact '${artifactName}' failed (attempt ${attempt}/${MAX_UPLOAD_ATTEMPTS}): ${e}`);
            if (attempt === MAX_UPLOAD_ATTEMPTS) {
                throw e;
            }
            await new Promise(r => setTimeout(r, 10000));
        }
    }
}

async function saveWarmCheckpoint(artifact, archTag, startedAt) {
    const elapsedSec = Date.now() / 1000 - startedAt;
    if (elapsedSec > 5.25 * 60 * 60) {
        console.log(
            `Skipping 100% warm checkpoint save (${(elapsedSec / 3600).toFixed(2)}h elapsed, near 6h runner limit).`
        );
        return;
    }

    // Remove only large non-Ninja intermediate outputs and final binary PDBs; keep obj/, gen/, .siso_*, .ninja_* intact.
    const prunePaths = [
        'C:\\helium-windows\\build\\download_cache',
        'C:\\helium-windows\\build\\src\\out\\Default\\chrome.7z',
        'C:\\helium-windows\\build\\src\\out\\Default\\chrome.packed.7z',
        'C:\\helium-windows\\build\\src\\out\\Default\\mini_installer.exe',
        'C:\\helium-windows\\build\\src\\out\\Default\\chrome.exe.pdb',
        'C:\\helium-windows\\build\\src\\out\\Default\\chrome.dll.pdb',
        'C:\\helium-windows\\build\\src\\out\\Default\\chrome_child.dll.pdb',
    ];
    for (const target of prunePaths) {
        await io.rmRF(target);
    }

    const scratchDir = getScratchDir();
    await io.rmRF(scratchDir);
    await io.mkdirP(scratchDir);

    try {
        const baseZip = path.join(scratchDir, 'checkpoint.zip');
        console.log(`Creating multi-part 100% warm checkpoint in ${scratchDir}...`);
        // 7z exits 0 (ok) or 1 (non-fatal symlink warnings); exit >= 2 is fatal.
        const zipCode = await exec.exec('7z', [
            'a', '-tzip', MULTIPART_VOLUME_ARG, baseZip,
            'C:\\helium-windows\\build\\src', '-mx=1', '-mtc=on',
        ], {ignoreReturnCode: true});
        if (zipCode >= 2) {
            throw new Error(`Failed to create 100% warm checkpoint archive (7z exit code ${zipCode})`);
        }

        const parts = fs.readdirSync(scratchDir)
            .filter(f => f.startsWith('checkpoint.zip.'))
            .sort();
        if (parts.length === 0) {
            throw new Error(`No split checkpoint volumes found in ${scratchDir}`);
        }

        let totalBytes = 0;
        for (const p of parts) {
            totalBytes += fs.statSync(path.join(scratchDir, p)).size;
        }
        console.log(
            `Created ${parts.length}-part warm checkpoint (${(totalBytes / (1024 ** 3)).toFixed(2)} GB total).`
        );

        for (let idx = 0; idx < parts.length; ++idx) {
            const volumePath = path.join(scratchDir, parts[idx]);
            const partName = `build-checkpoint-${archTag}-part${idx + 1}-of-${parts.length}`;
            await uploadArtifactWithRetry(
                artifact,
                partName,
                [volumePath],
                scratchDir,
                {retentionDays: CHECKPOINT_RETENTION_DAYS, compressionLevel: 0}
            );
            await io.rmRF(volumePath);
        }
        console.log(`Uploaded all ${parts.length} warm checkpoint volumes cleanly.`);
    } finally {
        await io.rmRF(scratchDir);
    }
}

async function run() {
    const started_at = Number(process.env.HELIUM_JOB_STARTED_AT) || Math.floor(Date.now() / 1000);

    process.on('SIGINT', function() {
    });
    const from_artifact = core.getBooleanInput('from_artifact', {required: true});
    const resume_from_run = (core.getInput('resume_from_run', {required: false}) || '').trim();
    const upload_final = core.getBooleanInput('upload_final', {required: false});

    const arm = core.getBooleanInput('arm', {required: false});
    console.log(`artifact: ${from_artifact}, resume_from_run: ${resume_from_run || 'none'}, upload_final: ${upload_final}`);

    const artifact = new DefaultArtifactClient();
    const archTag = arm ? 'arm64' : 'x86_64';
    const artifactName = `build-artifact-${archTag}`;

    if (upload_final) {
        const finalDirectory = core.getInput('final_directory', {required: true});
        const globber = await glob.create(path.join(finalDirectory, 'astero*'), {
            matchDirectories: false,
        });
        const packageList = await globber.glob();
        const finalArtifactName = `astero-${archTag}`;
        await uploadArtifactWithRetry(
            artifact,
            finalArtifactName,
            packageList,
            finalDirectory,
            {retentionDays: 30, compressionLevel: 0}
        );

        const {exitCode, stdout} = await exec.getExecOutput('python', [
            'helium-chromium\\utils\\helium_version.py',
            '--print',
            '--tree', 'helium-chromium',
            '--platform-tree', '.',
        ]);

        if (exitCode !== 0) {
            throw `failed getting version: ${exitCode}`;
        }
        core.setOutput('version', stdout.trim());
        core.setOutput('finished', true);

        const saveFinalCheckpoint = core.getBooleanInput('save_final_checkpoint', {required: false});
        if (saveFinalCheckpoint) {
            try {
                await saveWarmCheckpoint(artifact, archTag, started_at);
            } catch (err) {
                core.warning(`Non-fatal: failed to save 100% warm checkpoint: ${err.message || err}`);
            }
        }
        return;
    }

    if (resume_from_run && !from_artifact) {
        const checkpoint = await resolveResumeCheckpoint(
            resume_from_run,
            process.env.GITHUB_REPOSITORY,
            archTag
        );
        if (checkpoint) {
            await downloadAndExtractCheckpoint(checkpoint, process.env.GITHUB_REPOSITORY);
        }
    } else if (from_artifact) {
        const artifactInfo = await artifact.getArtifact(artifactName);
        await artifact.downloadArtifact(artifactInfo.artifact.id, {path: 'C:\\helium-windows\\build'});
        await exec.exec('7z', [
            'x', 'C:\\helium-windows\\build\\artifacts.zip',
            '-oC:\\helium-windows\\build', '-y',
        ]);
        await io.rmRF('C:\\helium-windows\\build\\artifacts.zip');
    }

    const args = ['build.py', '--ci', String(started_at)];
    if (process.env.HELIUM_BUILD_JOBS) {
        args.push('-j', process.env.HELIUM_BUILD_JOBS);
    } else if (process.env.RUNNER_ENVIRONMENT === 'github-hosted') {
        const jobs = Math.max(
            1,
            Math.min(os.availableParallelism(), Math.floor(os.freemem() / (3 * 1024 ** 3)))
        );
        args.push('-j', String(jobs));
    }

    if (arm) {
        args.push('--arm');
    }

    await exec.exec('python', ['-m', 'pip', 'install', 'requests', 'Pillow'], {
        cwd: 'C:\\helium-windows',
        ignoreReturnCode: true,
    });
    const retCode = await exec.exec('python', args, {
        cwd: 'C:\\helium-windows',
        ignoreReturnCode: true,
    });

    if (retCode > 0 && retCode !== 42) {
        throw `Unexpected return code: ${retCode}`;
    }

    core.setOutput('finished', retCode === 0);

    const package_here = retCode === 0 && core.getBooleanInput('package_here') &&
        Date.now() / 1000 - started_at < 5.2 * 60 * 60;
    core.setOutput('package_here', package_here);

    if (!package_here && core.getBooleanInput('save_artifact')) {
        await io.rmRF('C:\\helium-windows\\build\\download_cache');
        const scratchDir = getScratchDir();
        await io.rmRF(scratchDir);
        await io.mkdirP(scratchDir);
        const zipPath = path.join(scratchDir, 'artifacts.zip');
        try {
            // 7z exits 0 (ok) or 1 (non-fatal warnings like broken test symlinks); exit >= 2 is fatal (e.g. disk full)
            const zipCode = await exec.exec('7z', [
                'a', '-tzip', zipPath,
                'C:\\helium-windows\\build\\src', '-mx=1', '-mtc=on',
            ], {ignoreReturnCode: true});
            if (zipCode >= 2 || !fs.existsSync(zipPath)) {
                throw new Error(`Failed to create checkpoint archive (7z exit code ${zipCode})`);
            }
            const stat = fs.statSync(zipPath);
            console.log(`Created checkpoint archive: ${(stat.size / (1024 ** 3)).toFixed(2)} GB`);
            await uploadArtifactWithRetry(
                artifact,
                artifactName,
                [zipPath],
                scratchDir,
                {retentionDays: 4, compressionLevel: 0}
            );
        } finally {
            await io.rmRF(scratchDir);
        }
    }
}

module.exports = {selectCheckpointFromArtifacts};

if (require.main === module) {
    run().catch(err => core.setFailed(err.message));
}
