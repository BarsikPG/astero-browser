const core = require('@actions/core');
const io = require('@actions/io');
const exec = require('@actions/exec');
const {DefaultArtifactClient} = require('@actions/artifact');
const glob = require('@actions/glob');

const fs = require('fs');
const path = require('path');
const os = require('os');

async function run() {
    const started_at = Number(process.env.HELIUM_JOB_STARTED_AT) || Math.floor(Date.now() / 1000);

    process.on('SIGINT', function() {
    })
    const from_artifact = core.getBooleanInput('from_artifact', {required: true});
    const resume_from_run = (core.getInput('resume_from_run', {required: false}) || '').trim();
    const upload_final = core.getBooleanInput('upload_final', {required: false});

    const arm = core.getBooleanInput('arm', {required: false})
    console.log(`artifact: ${from_artifact}, resume_from_run: ${resume_from_run || 'none'}, upload_final: ${upload_final}`);

    const artifact = new DefaultArtifactClient();
    const artifactName = arm ? 'build-artifact-arm64' : 'build-artifact-x86_64';
    if (resume_from_run && !from_artifact && !upload_final) {
        const buildDir = 'C:\\helium-windows\\build';
        await io.mkdirP(buildDir);
        console.log(`Downloading checkpoint artifact '${artifactName}' from run ${resume_from_run}...`);
        await exec.exec('gh', [
            'run', 'download', resume_from_run,
            '--repo', process.env.GITHUB_REPOSITORY,
            '--name', artifactName,
            '--dir', buildDir
        ]);
        let zipFile = path.join(buildDir, 'artifacts.zip');
        if (!fs.existsSync(zipFile)) {
            const nested = path.join(buildDir, artifactName, 'artifacts.zip');
            if (fs.existsSync(nested)) {
                zipFile = nested;
            } else {
                throw new Error(`Artifact '${artifactName}' from run ${resume_from_run} did not contain artifacts.zip`);
            }
        }
        await exec.exec('7z', ['x', zipFile, `-o${buildDir}`, '-y']);
        await io.rmRF(zipFile);
        await exec.exec('python', ['scripts\\refresh_resumed_ui.py'], {
            cwd: 'C:\\helium-windows'
        });
    } else if (from_artifact && !upload_final) {
        const artifactInfo = await artifact.getArtifact(artifactName);
        await artifact.downloadArtifact(artifactInfo.artifact.id, {path: 'C:\\helium-windows\\build'});
        await exec.exec('7z', ['x', 'C:\\helium-windows\\build\\artifacts.zip',
            '-oC:\\helium-windows\\build', '-y']);
        await io.rmRF('C:\\helium-windows\\build\\artifacts.zip');
    }

    const args = ['build.py', '--ci', String(started_at)]
    if (process.env.HELIUM_BUILD_JOBS) {
        args.push('-j', process.env.HELIUM_BUILD_JOBS);
    } else if (process.env.RUNNER_ENVIRONMENT === 'github-hosted') {
        const jobs = Math.max(1, Math.min(os.availableParallelism(),
            Math.floor(os.freemem() / (3 * 1024 ** 3))));
        args.push('-j', String(jobs));
    }

    if (arm)
        args.push('--arm')

    if (upload_final) {
        const finalDirectory = core.getInput('final_directory', {required: true});
        const globber = await glob.create(path.join(finalDirectory, 'astero*'),
            {matchDirectories: false});
        let packageList = await globber.glob();
        const finalArtifactName = arm ? 'astero-arm64' : 'astero-x86_64';
        const maxUploadAttempts = 5;
        for (let attempt = 1; attempt <= maxUploadAttempts; ++attempt) {
            try {
                await artifact.deleteArtifact(finalArtifactName);
            } catch (e) {
                // ignored
            }
            try {
                await artifact.uploadArtifact(finalArtifactName, packageList,
                    finalDirectory, { retentionDays: 30, compressionLevel: 0 });
                break;
            } catch (e) {
                console.error(`Upload artifact failed: ${e}`);
                if (attempt === maxUploadAttempts) throw e;
                // Wait 10 seconds between the attempts
                await new Promise(r => setTimeout(r, 10000));
            }
        }

        const { exitCode, stdout } = await exec.getExecOutput('python', [
            'helium-chromium\\utils\\helium_version.py',
            '--print',
            '--tree', 'helium-chromium',
            '--platform-tree', '.'
        ]);

        if (exitCode !== 0) throw `failed getting version: ${exitCode}`;
        core.setOutput('version', stdout.trim());
        core.setOutput('finished', true);
        return;
    }

    await exec.exec('python', ['-m', 'pip', 'install', 'requests', 'Pillow'], {
        cwd: 'C:\\helium-windows',
        ignoreReturnCode: true
    });
    const retCode = await exec.exec('python', args, {
        cwd: 'C:\\helium-windows',
        ignoreReturnCode: true
    });

    if (retCode > 0 && retCode !== 42) {
        throw `Unexpected return code: ${retCode}`
    }

    core.setOutput('finished', retCode === 0);

    const package_here = retCode === 0 && core.getBooleanInput('package_here') &&
        Date.now() / 1000 - started_at < 5.2 * 60 * 60;
    core.setOutput('package_here', package_here);

    if (!package_here && core.getBooleanInput('save_artifact')) {
        await io.rmRF('C:\\helium-windows\\build\\download_cache');
        const zipPath = 'C:\\helium-windows\\artifacts.zip';
        await io.rmRF(zipPath);
        // 7z exits 0 (ok) or 1 (non-fatal warnings like broken test symlinks); exit >= 2 is fatal (e.g. disk full)
        const zipCode = await exec.exec('7z', ['a', '-tzip', zipPath,
            'C:\\helium-windows\\build\\src', '-mx=1', '-mtc=on'], {ignoreReturnCode: true});
        if (zipCode >= 2 || !fs.existsSync(zipPath)) {
            throw new Error(`Failed to create checkpoint archive (7z exit code ${zipCode})`);
        }
        const stat = fs.statSync(zipPath);
        console.log(`Created checkpoint archive: ${(stat.size / (1024 ** 3)).toFixed(2)} GB`);
        let uploaded = false;
        for (let i = 0; i < 5; ++i) {
            try {
                await artifact.deleteArtifact(artifactName);
            } catch (e) {
                // ignored
            }
            try {
                await artifact.uploadArtifact(artifactName, [zipPath],
                    'C:\\helium-windows', { retentionDays: 4, compressionLevel: 0 });
                uploaded = true;
                break;
            } catch (e) {
                console.error(`Upload artifact failed (attempt ${i + 1}/5): ${e}`);
                // Wait 10 seconds between the attempts
                await new Promise(r => setTimeout(r, 10000));
            }
        }
        if (!uploaded) {
            throw new Error(`Failed to upload checkpoint artifact ${artifactName} after 5 attempts`);
        }
    }
}

run().catch(err => core.setFailed(err.message));
