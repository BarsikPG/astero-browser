#!/usr/bin/env python3
# -*- coding: utf-8 -*-

# Copyright 2026 ASTERO Browser Authors
# Licensed under the terms of the GPL-3.0 license found in the LICENSE file.
"""Refresh ASTERO UI/core updates inside a resumed Chromium build checkpoint.

When resuming from a previous workflow run's build checkpoint, this script
updates only modified ASTERO source/resource files in-place so Ninja/Siso
recompiles only affected targets without invalidating earlier object files.
"""

import pathlib
import sys

ROOT_DIR = pathlib.Path(__file__).resolve().parent.parent
HELIUM_REPO = ROOT_DIR / 'helium-chromium'
DEFAULT_SOURCE_TREE = ROOT_DIR / 'build' / 'src'

sys.path.insert(0, str(HELIUM_REPO / 'devutils'))
from third_party import unidiff  # noqa: E402

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import fetch_shield_core  # noqa: E402

V023_SENTINELS = {
    'chrome/browser/ui/browser_ui_prefs.cc':
        'registry->RegisterBooleanPref(prefs::kHeliumGlobalPrivacyControl, true);',
    'chrome/browser/ui/layout_constants.cc':
        'return IsSpaciousUiDensity() ? 236 : 200;',
    'chrome/browser/ui/tabs/tab_style.cc':
        'constexpr int kSpaciousTabWidth = 256;',
    'chrome/browser/ui/views/tabs/common/tab_view.cc':
        'IsSpaciousUiDensity() ? 136 : 0',
    'chrome/browser/ui/views/location_bar/location_bar_view.cc':
        'return IsSpaciousUiDensity()',
    'ui/views/layout/layout_provider.cc':
        '{ShapeContextTokens::kMenuRadius, ShapeSysTokens::kMediumSmall}',
    'ui/views/controls/menu/menu_config.cc':
        'item_corner_radius = 8;',
    'chrome/browser/ui/toolbar/app_menu_model.cc':
        'AddTitle(u"ASTERO");',
    'chrome/browser/ui/views/toolbar/app_menu.cc':
        'constexpr int kCircularButtonSize = 30;',
    'chrome/browser/ui/views/tabs/common/tab_collection_animating_layout_manager.cc':
        'base::Milliseconds(230)',
    'chrome/browser/ui/views/status_bubble_views.h':
        'SetUrlChangedCallback',
    'chrome/browser/ui/views/status_bubble_views.cc':
        'StatusBubbleViews::SetUrlChangedCallback',
    'chrome/browser/ui/views/frame/contents_web_view.h':
        'link_peek_widget_',
    'chrome/browser/ui/views/frame/contents_web_view.cc':
        'ContentsWebView::ShowLinkPeek',
    'chrome/browser/themes/theme_service.h':
        'BrowserColorScheme::kDark;',
    'chrome/browser/themes/theme_service.cc':
        'ThemeService::BrowserColorScheme::kDark',
    'ui/color/ref_color_mixer.cc':
        'SkColorSetRGB(0x0B, 0x0D, 0x15)',
    'ui/color/sys_color_mixer.cc':
        'mixer[kColorSysHeader] = {dark_mode ? kColorRefNeutral8',
    'chrome/browser/ui/color/material_new_tab_page_color_mixer.cc':
        'ui::kColorRefNeutral15',
    'chrome/browser/ui/tabs/tab_strip_prefs.cc':
        'std::to_underlying(HeliumLayoutType::kVertical)',
    'chrome/browser/ui/views/toolbar/browser_app_menu_button.cc':
        'AppMenuIconController::IconType::kUpgradeNotification',
    'extensions/browser/api/storage/storage_frontend.cc':
        '"adguard-spyware-url"',
    'chrome/browser/ui/webui/new_tab_page/new_tab_page_ui.cc':
        'network::mojom::CSPDirectiveName::ConnectSrc',
}

SETTINGS_CSS_SENTINELS = (
    ('chrome/browser/resources/settings/settings_vars.css',
     '--cr-card-background-color: #131826;'),
    ('chrome/browser/resources/settings/settings_menu/settings_menu.css',
     'background-color: rgba(215, 228, 255, 0.07);'),
    ('chrome/browser/resources/settings/settings_page/settings_section.css',
     'border: 1px solid rgba(215, 228, 255, 0.08);'),
)

SESSIONS_PRIVACY_SENTINELS = {
    'content/public/browser/BUILD.gn':
        '"helium_noise_tokens.h",',
    'content/browser/renderer_host/navigation_request.cc':
        'origin_to_commit.value(), partition_domain, partition_name);',
    'content/browser/renderer_host/render_frame_host_impl.cc':
        'new_sp_config.partition_domain(), new_sp_config.partition_name());',
    'content/browser/service_worker/service_worker_version.cc':
        'browser_context, key_, partition_domain, partition_name);',
    'third_party/blink/renderer/core/dom/document.cc':
        '0x7265637458ULL',
    'third_party/blink/renderer/core/dom/element.cc':
        'const double nx = GetDocument().GetNoiseFactorX();',
    'third_party/blink/renderer/core/dom/range.cc':
        'const double nx = owner_document_->GetNoiseFactorX();',
    'third_party/blink/renderer/modules/canvas/canvas2d/base_rendering_context_2d.cc':
        'double text_noise = 1.0;',
    'chrome/browser/ui/browser_ui_prefs.cc':
        'blink::kWebRTCIPHandlingDisableNonProxiedUdp',
    'chrome/browser/net/proxy_config_monitor.h':
        'GetLatestProxyConfig() const;',
    'chrome/browser/net/proxy_config_monitor.cc':
        'ProxyConfigMonitor::GetLatestProxyConfig() const',
    'chrome/browser/net/BUILD.gn':
        '"//brave/components/containers/core/browser",',
    'chrome/browser/net/profile_network_context_service.h':
        'container_proxy_clients_;',
    'chrome/browser/net/profile_network_context_service.cc':
        'ProfileNetworkContextService::UpdateContainerProxies()',
    'chrome/browser/BUILD.gn':
        '"//brave/components/containers/core/browser",',
    'chrome/browser/chrome_content_browser_client.cc':
        'AutoContainerProxyLoginDelegate',
    'chrome/app/chrome_command_ids.h':
        'IDC_ASTERO_SESSIONS_MENU',
    'chrome/browser/ui/tabs/BUILD.gn':
        '"//brave/browser/ui/containers:astero_menu",',
    'chrome/browser/ui/tabs/tab_menu_model.h':
        'astero_session_submenu_;',
    'chrome/browser/ui/tabs/tab_menu_model.cc':
        'IDC_ASTERO_SESSIONS_MENU',
    'chrome/browser/renderer_context_menu/BUILD.gn':
        '"//brave/browser/ui/containers:astero_menu",',
    'chrome/browser/renderer_context_menu/render_view_context_menu.h':
        'astero_session_submenu_;',
    'chrome/browser/renderer_context_menu/render_view_context_menu.cc':
        'IDC_ASTERO_SESSIONS_MENU',
    'chrome/browser/ui/toolbar/BUILD.gn':
        '"//brave/browser/ui/containers:astero_menu",',
    'chrome/browser/ui/toolbar/app_menu_model.cc':
        'IDC_ASTERO_SESSIONS_MENU',
    'chrome/browser/ui/views/tabs/common/BUILD.gn':
        '"//brave/browser/containers",',
    'chrome/browser/ui/views/tabs/common/tab_view.cc':
        'containers::GetContainerIdForWebContents(wc)',
    'chrome/browser/ui/views/tabs/BUILD.gn':
        '"//brave/browser/containers",',
    'chrome/browser/ui/views/tabs/tab.cc':
        'containers::GetContainerIdForWebContents(wc)',
    'chrome/browser/ui/webui/new_tab_page/BUILD.gn':
        '"//brave/browser/ui/containers:astero_webui",',
    'chrome/browser/ui/webui/new_tab_page/new_tab_page_ui.cc':
        'AsteroSessionsWebUIHandler',
}

SHARE_VIRAL_SENTINELS = {
    'chrome/browser/renderer_context_menu/render_view_context_menu.cc':
        'kIdcAsteroQuoteCard',
    'chrome/browser/ui/toolbar/app_menu_model.cc':
        'kIdcAsteroShareTabs',
}

SHIELD_VPN_SENTINELS = {
    'chrome/browser/net/proxy_config_monitor.h':
        'RefreshShieldVpnProxy();',
    'chrome/browser/net/proxy_config_monitor.cc':
        'BuildActiveShieldProxyConfig()',
    'chrome/browser/net/profile_network_context_service.cc':
        'kAsteroVpnRuntimeRevision',
    'chrome/browser/ui/toolbar/app_menu_model.cc':
        'kIdcAsteroShieldVpn',
    'chrome/installer/mini_installer/chrome.release':
        'astero_shield_core.exe: %(VersionDir)s\\',
    'chrome/tools/build/win/FILES.cfg':
        "'filename': 'astero_shield_core.exe',",
}

RAM_RADAR_SENTINELS = {
    'chrome/browser/ui/toolbar/app_menu_model.cc':
        'kIdcAsteroRamRadar',
}

OVERLAY_CPP_FILES = (
    'components/helium_services/helium_services_helpers.cc',
    'chrome/browser/win/winsparkle_glue.cc',
    'chrome/installer/helium_update_helper/payload_verifier.cc',
    'brave/app/containers_strings.grdp',
    'brave/browser/ui/containers/BUILD.gn',
    'brave/browser/ui/containers/astero_session_menu_model.h',
    'brave/browser/ui/containers/astero_session_menu_model.cc',
    'brave/browser/ui/containers/astero_sessions_webui_handler.h',
    'brave/browser/ui/containers/astero_sessions_webui_handler.cc',
    'brave/browser/ui/containers/astero_share_cards.h',
    'brave/browser/ui/containers/astero_share_cards.cc',
    'brave/browser/ui/containers/astero_shield_vpn_manager.h',
    'brave/browser/ui/containers/astero_shield_vpn_manager.cc',
    'brave/components/containers/core/browser/BUILD.gn',
    'brave/components/containers/core/browser/container_proxy_utils.h',
    'brave/components/containers/core/browser/container_proxy_utils.cc',
    'brave/components/containers/core/browser/pref_names.h',
    'brave/components/containers/core/browser/prefs_registration.cc',
    'brave/components/containers/core/common/features.cc',
    'content/browser/helium_noise/noise_token_data.h',
    'content/browser/helium_noise/noise_token_data.cc',
    'content/public/browser/helium_noise_tokens.h',
)

SHIELD_ICON_MAPPINGS = (
    ('shield_16.png', 'third_party/ublock/img/icon_16.png'),
    ('shield_32.png', 'third_party/ublock/img/icon_32.png'),
    ('shield_64.png', 'third_party/ublock/img/icon_64.png'),
    ('shield_128.png', 'third_party/ublock/img/icon_128.png'),
    ('shield_16_off.png', 'third_party/ublock/img/icon_16-off.png'),
    ('shield_32_off.png', 'third_party/ublock/img/icon_32-off.png'),
    ('shield_64_off.png', 'third_party/ublock/img/icon_64-off.png'),
)


def apply_unidiff_file(original_text: str, patched_file) -> str:
    """Apply a single unidiff PatchedFile cleanly to text."""
    lines = original_text.splitlines(keepends=True)
    for hunk in reversed(patched_file):
        src_lines = []
        dst_lines = []
        for line in hunk:
            if line.is_context:
                src_lines.append(line.value)
                dst_lines.append(line.value)
            elif line.is_removed:
                src_lines.append(line.value)
            elif line.is_added:
                dst_lines.append(line.value)

        start_idx = hunk.source_start - 1
        found_idx = None
        if lines[start_idx:start_idx + len(src_lines)] == src_lines:
            found_idx = start_idx
        else:
            matches = [
                i for i in range(0, len(lines) - len(src_lines) + 1)
                if lines[i:i + len(src_lines)] == src_lines
            ]
            if matches:
                found_idx = min(matches, key=lambda i: abs(i - start_idx))

        if found_idx is None:
            raise RuntimeError(
                f'Hunk mismatch in {patched_file.path} at line {hunk.source_start}:\n'
                f'Expected: {src_lines[:4]!r}\n'
                f'Actual:   {lines[start_idx:start_idx + 4]!r}'
            )
        lines[found_idx:found_idx + len(src_lines)] = dst_lines
    return ''.join(lines)


def replace_exact_once(text: str, old: str, new: str, label: str) -> str:
    count = text.count(old)
    if count != 1:
        raise RuntimeError(f'Expected 1 occurrence for {label}, found {count}')
    return text.replace(old, new, 1)


def load_patch_map(patch_path: pathlib.Path) -> dict:
    patch_set = unidiff.PatchSet(patch_path.read_text(encoding='utf-8'))
    return {pf.path: pf for pf in patch_set}


def refresh_app_css(src_tree: pathlib.Path, ntp_patches: dict) -> None:
    rel = 'chrome/browser/resources/new_tab_page/app.css'
    target = src_tree / rel
    text = target.read_text(encoding='utf-8')
    if ('background-color: #07090f;' in text
            and '#asteroQuickDock' in text
            and '.astero-dock-update' in text
            and '#asteroAiDrawer' in text
            and '#asteroSessionsDrawer' in text
            and '#asteroSessionsHeader' in text
            and '#asteroShareDrawer' in text
            and '#asteroVpnDrawer' in text
            and '#asteroVpnPowerBtn' in text
            and '#asteroRadarDrawer' in text
            and '#asteroBrandLogo' in text
            and ".astero-swatch[data-color='#1a73e8'] {\n  background: #1a73e8;" in text
            and "data-theme='nebula'" in text
            and 'padding-top: var(--ntp-one-google-bar-height);' not in text
            and 'justify-content: flex-start;' in text):
        print(f'[refresh] {rel}: already up-to-date')
        return

    marker = '\n/* ASTERO Native Start Page (compiled directly into Chromium WebUI) */\n'
    idx = text.find(marker)
    if idx != -1 and ('justify-content: flex-start;' in text
                      and 'padding-top: var(--ntp-one-google-bar-height);' not in text):
        patched_file = ntp_patches[rel]
        added_lines = [line.value for hunk in patched_file for line in hunk if line.is_added]
        full_added = ''.join(added_lines)
        m_idx = full_added.find('/* ASTERO Native Start Page')
        if m_idx == -1:
            raise RuntimeError(f'Could not find ASTERO block inside patch for {rel}')
        updated = text[:idx + 1] + full_added[m_idx:]
    else:
        base_text = text[:idx] if idx != -1 else text
        updated = apply_unidiff_file(base_text, ntp_patches[rel])
    target.write_text(updated, encoding='utf-8', newline='\n')
    print(f'[refresh] {rel}: updated cleanly ({len(updated)} bytes)')


def refresh_app_html(src_tree: pathlib.Path, ntp_patches: dict) -> None:
    rel = 'chrome/browser/resources/new_tab_page/app.html'
    target = src_tree / rel
    text = target.read_text(encoding='utf-8')
    if ('id="asteroAiDrawer"' in text
            and 'id="asteroSessionsDrawer"' in text
            and 'id="asteroSessionsHeader"' in text
            and 'id="asteroShareDrawer"' in text
            and 'id="asteroVpnDrawer"' in text
            and 'id="asteroRadarDrawer"' in text
            and 'id="asteroBrandLogo"' in text
            and 'onAsteroRadarSleepAllClick_' in text
            and 'onAsteroVpnPowerClick_' in text
            and 'onAsteroCopyPackClick_' in text
            and 'onAsteroSessionFormSubmit_' in text):
        print(f'[refresh] {rel}: already up-to-date')
        return

    if 'id="asteroSpaceLayer"' in text:
        s_start = text.find('      <div id="asteroSpaceLayer"')
        s_end = text.find('      ${this.lazyRender_ ? html`', s_start)
        if s_start == -1 or s_end == -1:
            raise RuntimeError(f'Could not locate existing ASTERO block in {rel}')
        added = ''.join(
            line.value for hunk in ntp_patches[rel] for line in hunk if line.is_added
        )
        updated = text[:s_start] + added + text[s_end:]
    else:
        updated = apply_unidiff_file(text, ntp_patches[rel])

    target.write_text(updated, encoding='utf-8', newline='\n')
    print(f'[refresh] {rel}: updated cleanly ({len(updated)} bytes)')


def refresh_app_ts(src_tree: pathlib.Path, ntp_patches: dict) -> None:
    rel = 'chrome/browser/resources/new_tab_page/app.ts'
    target = src_tree / rel
    text = target.read_text(encoding='utf-8')
    search_replacement = (
        "      const searchBase = ['https://www.', 'google', '.com/search?q='].join('');\n"
        "      target = `${searchBase}${encodeURIComponent(raw)}`;\n"
    )
    if ('onAsteroSessionFormSubmit_' in text
            and 'onAsteroCopyPackClick_' in text
            and 'onAsteroVpnPowerClick_' in text
            and 'asteroVpnConnect' in text
            and 'onAsteroRadarSleepAllClick_' in text
            and 'asteroRadarGetState' in text
            and 'asteroB64UrlDecode_(str: string): ArrayBuffer' in text
            and '// eslint-disable-next-line no-restricted-imports' in text
            and "import {sendWithPromise} from 'chrome://resources/js/cr.js';" in text
            and search_replacement in text):
        print(f'[refresh] {rel}: already up-to-date')
        return

    if 'asteroSlogan_:' in text:
        updated = text.replace(
            '// eslint-disable-next-line no-restricted-imports\n', '').replace(
            "import {sendWithPromise} from 'chrome://resources/js/cr.js';\n", '')
        p_start = updated.find('      asteroTime_: {type: String},\n')
        p_end = updated.find('      showCustomize_: {type: Boolean},', p_start)
        if p_start != -1 and p_end != -1:
            updated = updated[:p_start] + updated[p_end:]

        f_start = updated.find("  protected accessor asteroTime_: string = '';\n")
        f_end = updated.find('  protected accessor showCustomize_: boolean = false;', f_start)
        if f_start != -1 and f_end != -1:
            updated = updated[:f_start] + updated[f_end:]

        c_anchor = '    this.initializeContextMenuAnimationState_();\n'
        c_start = updated.find(c_anchor)
        c_end = updated.find('  override disconnectedCallback() {', c_start)
        if c_start != -1 and c_end != -1:
            updated = updated[:c_start + len(c_anchor)] + '  }\n\n' + updated[c_end:]

        d_anchor = '    this.eventTracker_.removeAll();\n'
        d_start = updated.find(d_anchor)
        d_end = updated.find('  override willUpdate(', d_start)
        if d_start != -1 and d_end != -1:
            updated = updated[:d_start + len(d_anchor)] + '  }\n\n' + updated[d_end:]

        m_anchor = '  protected onUndoButtonClick_() {}\n\n'
        m_start = updated.find(m_anchor)
        m_end = updated.find('  private onShowComposeboxChange_() {', m_start)
        if m_start != -1 and m_end != -1:
            updated = updated[:m_start + len(m_anchor)] + updated[m_end:]

        updated = apply_unidiff_file(updated, ntp_patches[rel])
    else:
        updated = apply_unidiff_file(text, ntp_patches[rel])

    target.write_text(updated, encoding='utf-8', newline='\n')
    print(f'[refresh] {rel}: updated cleanly ({len(updated)} bytes)')


def refresh_history_css(src_tree: pathlib.Path, hist_patches: dict) -> None:
    specs = (
        (
            'chrome/browser/resources/history/shared_vars.css',
            '\n/* ASTERO Safari/Brave smooth History spacing vars */\n',
            '--cr-card-border-radius: 14px;',
        ),
        (
            'chrome/browser/resources/history/history_item.css',
            '\n/* ASTERO Safari/Brave smooth History typography and row transitions */\n',
            "font-family: 'SF Pro Text'",
        ),
    )
    for rel, old_marker, new_sentinel in specs:
        target = src_tree / rel
        text = target.read_text(encoding='utf-8')
        idx = text.find(old_marker)
        if idx == -1 and new_sentinel in text:
            print(f'[refresh] {rel}: already up-to-date')
            continue
        if idx == -1:
            raise RuntimeError(f'Could not find previous ASTERO block marker in {rel}')
        base_text = text[:idx]
        updated = apply_unidiff_file(base_text, hist_patches[rel])
        target.write_text(updated, encoding='utf-8', newline='\n')
        print(f'[refresh] {rel}: updated cleanly ({len(updated)} bytes)')


def refresh_settings_css(src_tree: pathlib.Path, settings_patches: dict) -> None:
    for rel, sentinel in SETTINGS_CSS_SENTINELS:
        if rel not in settings_patches:
            raise RuntimeError(f'Missing {rel} in astero-settings-style.patch')
        target = src_tree / rel
        text = target.read_text(encoding='utf-8')
        if sentinel in text:
            print(f'[refresh] {rel}: already up-to-date')
            continue
        updated = apply_unidiff_file(text, settings_patches[rel])
        target.write_text(updated, encoding='utf-8', newline='\n')
        print(f'[refresh] {rel}: updated cleanly ({len(updated)} bytes)')


def refresh_v023_safari_ui(src_tree: pathlib.Path, ui_patches: dict) -> None:
    for rel, sentinel in V023_SENTINELS.items():
        if rel not in ui_patches:
            raise RuntimeError(f'Missing {rel} in astero-v023-safari-ui.patch')
        target = src_tree / rel
        text = target.read_text(encoding='utf-8')
        if sentinel in text:
            print(f'[refresh] {rel}: already up-to-date')
            continue
        if (rel == 'chrome/browser/ui/browser_ui_prefs.cc'
                and 'std::to_underlying(HeliumUiDensity::kSpacious)' in text):
            updated = text
            if 'prefs::kHeliumMinimalLocationBar, false' in updated:
                updated = replace_exact_once(
                    updated,
                    '  registry->RegisterBooleanPref(prefs::kHeliumMinimalLocationBar, false);',
                    '  registry->RegisterBooleanPref(prefs::kHeliumMinimalLocationBar, true);',
                    f'{rel}:kHeliumMinimalLocationBar',
                )
            if 'prefs::kEnableDoNotTrack, false' in updated:
                updated = replace_exact_once(
                    updated,
                    '  registry->RegisterBooleanPref(\n'
                    '      prefs::kEnableDoNotTrack, false,\n'
                    '      user_prefs::PrefRegistrySyncable::SYNCABLE_PREF);',
                    '  registry->RegisterBooleanPref(\n'
                    '      prefs::kEnableDoNotTrack, true,\n'
                    '      user_prefs::PrefRegistrySyncable::SYNCABLE_PREF);',
                    f'{rel}:kEnableDoNotTrack',
                )
            updated = replace_exact_once(
                updated,
                '  registry->RegisterBooleanPref(prefs::kHeliumGlobalPrivacyControl, false);',
                '  registry->RegisterBooleanPref(prefs::kHeliumGlobalPrivacyControl, true);',
                f'{rel}:kHeliumGlobalPrivacyControl',
            )
        elif (rel == 'chrome/browser/ui/layout_constants.cc'
                and 'return touch_ui ? 36 : (spacious ? 36 : 28);' in text):
            updated = replace_exact_once(
                text,
                '  return IsSpaciousUiDensity() ? 220 : 200;',
                '  return IsSpaciousUiDensity() ? 236 : 200;',
                f'{rel}:GetVerticalTabStripDefaultUncollapsedWidth',
            )
        else:
            updated = apply_unidiff_file(text, ui_patches[rel])
        target.write_text(updated, encoding='utf-8', newline='\n')
        print(f'[refresh] {rel}: updated cleanly ({len(updated)} bytes)')


def refresh_sessions_privacy(src_tree: pathlib.Path, sp_patches: dict) -> bool:
    gn_changed = False
    for rel, sentinel in SESSIONS_PRIVACY_SENTINELS.items():
        if rel not in sp_patches:
            raise RuntimeError(f'Missing {rel} in astero-sessions-privacy.patch')
        target = src_tree / rel
        text = target.read_text(encoding='utf-8')
        if sentinel in text:
            print(f'[refresh] {rel}: already up-to-date')
            continue
        updated = apply_unidiff_file(text, sp_patches[rel])
        target.write_text(updated, encoding='utf-8', newline='\n')
        print(f'[refresh] {rel}: updated cleanly ({len(updated)} bytes)')
        if rel.endswith('BUILD.gn'):
            gn_changed = True
    return gn_changed


def refresh_share_viral(src_tree: pathlib.Path, share_patches: dict) -> None:
    for rel, sentinel in SHARE_VIRAL_SENTINELS.items():
        if rel not in share_patches:
            raise RuntimeError(f'Missing {rel} in astero-share-viral.patch')
        target = src_tree / rel
        text = target.read_text(encoding='utf-8')
        if sentinel in text:
            print(f'[refresh] {rel}: already up-to-date')
            continue
        updated = apply_unidiff_file(text, share_patches[rel])
        target.write_text(updated, encoding='utf-8', newline='\n')
        print(f'[refresh] {rel}: updated cleanly ({len(updated)} bytes)')


def refresh_shield_vpn(src_tree: pathlib.Path, vpn_patches: dict) -> None:
    for rel, sentinel in SHIELD_VPN_SENTINELS.items():
        if rel not in vpn_patches:
            raise RuntimeError(f'Missing {rel} in astero-shield-vpn.patch')
        target = src_tree / rel
        text = target.read_text(encoding='utf-8')
        if sentinel in text:
            print(f'[refresh] {rel}: already up-to-date')
            continue
        updated = apply_unidiff_file(text, vpn_patches[rel])
        target.write_text(updated, encoding='utf-8', newline='\n')
        print(f'[refresh] {rel}: updated cleanly ({len(updated)} bytes)')


def refresh_ram_radar(src_tree: pathlib.Path, radar_patches: dict) -> None:
    for rel, sentinel in RAM_RADAR_SENTINELS.items():
        if rel not in radar_patches:
            raise RuntimeError(f'Missing {rel} in astero-ram-radar.patch')
        target = src_tree / rel
        text = target.read_text(encoding='utf-8')
        if sentinel in text:
            print(f'[refresh] {rel}: already up-to-date')
            continue
        updated = apply_unidiff_file(text, radar_patches[rel])
        target.write_text(updated, encoding='utf-8', newline='\n')
        print(f'[refresh] {rel}: updated cleanly ({len(updated)} bytes)')


def copy_if_changed(src_path: pathlib.Path, dst_path: pathlib.Path, label: str) -> bool:
    if not src_path.is_file():
        raise RuntimeError(f'Missing source asset: {src_path}')
    src_bytes = src_path.read_bytes()
    if dst_path.is_file() and dst_path.read_bytes() == src_bytes:
        print(f'[refresh] {label}: already up-to-date')
        return False
    dst_path.parent.mkdir(parents=True, exist_ok=True)
    dst_path.write_bytes(src_bytes)
    print(f'[refresh] {label}: copied cleanly ({len(src_bytes)} bytes)')
    return True


def refresh_gn_args(src_tree: pathlib.Path) -> None:
    args_path = src_tree / 'out' / 'Default' / 'args.gn'
    if not args_path.is_file():
        print('[refresh] out/Default/args.gn: not present yet (will be generated normally)')
        return

    desired_keys = (
        'enable_winsparkle',
        'winsparkle_authenticode_org',
        'winsparkle_ed_key',
    )
    desired_lines = {}
    for raw_line in (ROOT_DIR / 'flags.windows.gn').read_text(encoding='utf-8').splitlines():
        line = raw_line.strip()
        if not line or line.startswith('#'):
            continue
        key = line.split('=', 1)[0].strip()
        if key in desired_keys:
            desired_lines[key] = line

    if len(desired_lines) != len(desired_keys):
        missing = [k for k in desired_keys if k not in desired_lines]
        raise RuntimeError(f'Missing WinSparkle flags in flags.windows.gn: {missing}')

    orig_text = args_path.read_text(encoding='utf-8')
    lines = orig_text.splitlines(keepends=True)
    seen = set()
    updated_lines = []
    for line in lines:
        stripped = line.strip()
        key = stripped.split('=', 1)[0].strip() if '=' in stripped and not stripped.startswith('#') else ''
        if key in desired_lines:
            ending = '\n' if line.endswith('\n') else ''
            updated_lines.append(desired_lines[key] + ending)
            seen.add(key)
        else:
            updated_lines.append(line)

    for key in desired_keys:
        if key not in seen:
            if updated_lines and not updated_lines[-1].endswith('\n'):
                updated_lines[-1] += '\n'
            updated_lines.append(desired_lines[key] + '\n')

    new_text = ''.join(updated_lines)
    if new_text == orig_text:
        print('[refresh] out/Default/args.gn: already up-to-date')
        return

    args_path.write_text(new_text, encoding='utf-8', newline='\n')
    build_ninja = src_tree / 'out' / 'Default' / 'build.ninja'
    build_ninja.unlink(missing_ok=True)
    print('[refresh] out/Default/args.gn: updated WinSparkle flags and cleared build.ninja for gn gen')


def refresh_version(src_tree: pathlib.Path) -> None:
    patch_rev = (HELIUM_REPO / 'revision.txt').read_text(encoding='utf-8').strip()
    plat_rev = (ROOT_DIR / 'revision.txt').read_text(encoding='utf-8').strip()
    desired = {
        'HELIUM_PATCH': f'HELIUM_PATCH={patch_rev}',
        'HELIUM_PLATFORM': f'HELIUM_PLATFORM={plat_rev}',
    }
    version_path = src_tree / 'chrome' / 'VERSION'
    orig_text = version_path.read_text(encoding='utf-8')
    lines = orig_text.splitlines(keepends=True)
    seen = set()
    for idx, line in enumerate(lines):
        for key, target_line in desired.items():
            if line.startswith(f'{key}='):
                ending = '\n' if line.endswith('\n') else ''
                lines[idx] = target_line + ending
                seen.add(key)
    for key, target_line in desired.items():
        if key not in seen:
            if lines and not lines[-1].endswith('\n'):
                lines[-1] += '\n'
            lines.append(target_line + '\n')
    new_text = ''.join(lines)
    if new_text == orig_text:
        print(
            f'[refresh] chrome/VERSION: already at '
            f'HELIUM_PATCH={patch_rev}, HELIUM_PLATFORM={plat_rev}'
        )
        return
    version_path.write_text(new_text, encoding='utf-8', newline='\n')
    print(
        f'[refresh] chrome/VERSION: bumped to '
        f'HELIUM_PATCH={patch_rev}, HELIUM_PLATFORM={plat_rev}'
    )


def main() -> None:
    src_tree = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_SOURCE_TREE
    if not (src_tree / 'BUILD.gn').exists():
        raise RuntimeError(f'Chromium source tree not found at {src_tree}')

    ntp_patches = load_patch_map(
        HELIUM_REPO / 'patches' / 'helium' / 'ui' / 'astero-new-tab-page.patch')
    hist_patches = load_patch_map(
        HELIUM_REPO / 'patches' / 'helium' / 'ui' / 'astero-history-style.patch')
    settings_patches = load_patch_map(
        HELIUM_REPO / 'patches' / 'helium' / 'ui' / 'astero-settings-style.patch')
    v023_patches = load_patch_map(
        HELIUM_REPO / 'patches' / 'helium' / 'ui' / 'astero-v023-safari-ui.patch')
    sp_patches = load_patch_map(
        HELIUM_REPO / 'patches' / 'helium' / 'ui' / 'astero-sessions-privacy.patch')
    share_patches = load_patch_map(
        HELIUM_REPO / 'patches' / 'helium' / 'ui' / 'astero-share-viral.patch')
    vpn_patches = load_patch_map(
        HELIUM_REPO / 'patches' / 'helium' / 'ui' / 'astero-shield-vpn.patch')
    radar_patches = load_patch_map(
        HELIUM_REPO / 'patches' / 'helium' / 'ui' / 'astero-ram-radar.patch')

    refresh_app_css(src_tree, ntp_patches)
    refresh_app_html(src_tree, ntp_patches)
    refresh_app_ts(src_tree, ntp_patches)
    refresh_history_css(src_tree, hist_patches)
    refresh_settings_css(src_tree, settings_patches)
    refresh_v023_safari_ui(src_tree, v023_patches)
    gn_changed = refresh_sessions_privacy(src_tree, sp_patches)
    refresh_share_viral(src_tree, share_patches)
    refresh_shield_vpn(src_tree, vpn_patches)
    refresh_ram_radar(src_tree, radar_patches)

    for rel in OVERLAY_CPP_FILES:
        changed = copy_if_changed(
            HELIUM_REPO / 'chromium' / rel,
            src_tree / rel,
            rel,
        )
        if changed and rel.endswith('BUILD.gn'):
            gn_changed = True

    for src_name, dst_rel in SHIELD_ICON_MAPPINGS:
        copy_if_changed(
            HELIUM_REPO / 'resources' / 'shield' / src_name,
            src_tree / dst_rel,
            dst_rel,
        )

    refresh_gn_args(src_tree)
    if gn_changed:
        build_ninja = src_tree / 'out' / 'Default' / 'build.ninja'
        if build_ninja.exists():
            build_ninja.unlink()
            print('[refresh] Cleared out/Default/build.ninja so gn gen picks up updated BUILD.gn targets')
    if (src_tree / 'out' / 'Default').exists():
        fetch_shield_core.ensure_shield_core(src_tree / 'out' / 'Default')
    refresh_version(src_tree)
    print('[refresh] All ASTERO v0.23.2.0 files verified and refreshed.')


if __name__ == '__main__':
    main()
