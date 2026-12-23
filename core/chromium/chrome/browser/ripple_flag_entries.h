// Copyright 2025 The Helium Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_RIPPLE_FLAG_ENTRIES_H_
#define CHROME_BROWSER_RIPPLE_FLAG_ENTRIES_H_
{kRippleFlagFormattingSentinel, "", "", flags_ui::kFlagInfrastructure,
 SINGLE_VALUE_TYPE("")},
    // core
    {ripple::kEnergySaverFrameRateCommandLine,
     "Maximum frame rate for Energy Saver",
     "Configures the frame rate the browser is throttled to when Energy Saver "
     "is enabled. Ripple flag.",
     kOsDesktop, MULTI_VALUE_TYPE(ripple::kEnergySaverFrameRateChoices)},
    {"bookmark-open-all-confirmation", "Bookmark open-all confirmation",
     "Controls whether Ripple asks for confirmation before opening 15 or more "
     "bookmarks at once. Ripple flag.",
     kOsDesktop, FEATURE_VALUE_TYPE(features::kBookmarkOpenAllConfirmation)},
    {ripple::kChannelCommandLine, "Update channel",
     "Selects which update channel to use for update checking. Ripple flag.",
     kOsAll, MULTI_VALUE_TYPE(ripple::kChannelChoices)},
    {ripple::kUpdateServerUrlCommandLine, "Update server URL",
     "Overrides the default URL for fetching updates. Should be used only for "
     "testing. Ripple flag.",
     kOsDesktop, STRING_VALUE_TYPE(ripple::kUpdateServerUrlCommandLine, "")},
    {ripple::kComponentServerUrlCommandLine, "Component update server URL",
     "Overrides the default URL for fetching component updates, such as "
     "opencrlset. Should be used only for testing. Ripple flag.",
     kOsDesktop, STRING_VALUE_TYPE(ripple::kComponentServerUrlCommandLine, "")},
    {ripple::kMiddleClickAutoscrollCommandLine, "Middle Click Autoscroll",
     "Enables autoscroll on middle click. Ripple flag, Chromium feature.",
     kOsDesktop,
     FEATURE_VALUE_TYPE(blink::features::kRippleMiddleClickAutoscroll)},
#if BUILDFLAG(ENTERPRISE_CACHE_ENCRYPTION)
    {ripple::kEnableCacheEncryptionCommandLine,
     "HTTP cache encryption",
     "Encrypts the HTTP cache on disk via a key stored by the operating "
     "system. On Linux, falls back to a plain key if no secure keystore is "
     "available. Beware, toggling this feature will clear the cache. "
     "Ripple flag, Chromium feature.",
     kOsAll,
     SINGLE_VALUE_TYPE(ripple::kEnableCacheEncryptionCommandLine)},
#endif
    {ripple::kRippleNoiseCommandLine, "Ripple Noise",
     "Ripple's anti-fingerprinting functionality. Adds insignificant noise to "
     "various features to deceive fingerprinting scripts. Enabled by default, "
     "must be enabled for other anti-fingerprinting features to work. Ripple "
     "flag.",
     kOsAll, FEATURE_VALUE_TYPE(blink::features::kRippleNoise)},
    {ripple::kRippleNoiseCanvasCommandLine,
     "[Ripple Noise] Canvas pixel noising",
     "Adds insignificant noise to canvas pixels during readback to deceive "
     "canvas-based fingerprinting. Ripple flag.",
     kOsAll, FEATURE_VALUE_TYPE(blink::features::kRippleNoiseCanvas)},
    {ripple::kRippleNoiseAudioCommandLine,
     "[Ripple Noise] Jitter audio context data",
     "Adds insignificant jitter to audio data to deceive AudioContext-based "
     "fingerprinting. Ripple flag.",
     kOsAll, FEATURE_VALUE_TYPE(blink::features::kRippleNoiseAudio)},
    {ripple::kRippleNoiseCpuCoresCommandLine,
     "[Ripple Noise] Randomize number of CPU cores",
     "Randomizes the number of cores returned by "
     "`navigator.hardwareConcurrency` in a reasonable range. Ripple flag.",
     kOsAll, FEATURE_VALUE_TYPE(blink::features::kRippleNoiseCpuCores)},
    {"ripple-containers", "Container tabs",
     "Lets tabs be opened in containers, which keep cookies and other site "
     "data separate from each other and from regular tabs. Ripple flag.",
     kOsDesktop, FEATURE_VALUE_TYPE(containers::features::kContainers)},
    // core/network
    {ripple::kDisableEchCommandLine, "Disable Encrypted Client Hello (ECH)",
     "Disables TLS Encrypted Client Hello, reducing traffic privacy when "
     "accessing websites that support ECH. Use this flag only if ECH is "
     "blocked on your network. Ripple flag.",
     kOsAll, SINGLE_VALUE_TYPE(ripple::kDisableEchCommandLine)},
    {"quic-v2-only", "Use only QUIC v2 for HTTP/3",
     "Restricts HTTP/3 connections to QUIC v2 instead of default QUIC v1. This "
     "may help on networks that block QUIC v1 but do not recognize QUIC v2. It "
     "does not force QUIC on unsupported sites. Connections may fall back to "
     "TCP when the server does not support QUIC v2. Ripple flag.",
     kOsAll, SINGLE_VALUE_TYPE_AND_VALUE(switches::kQuicVersion, "RFCv2")},
    {ripple::kRippleSplitClientHelloCommandLine,
     "Random TLS ClientHello splitting",
     "Splits outgoing TLS ClientHello messages across two TLS records at a "
     "random point. The split targets the visible server name, or the ECH "
     "extension when ECH is used. This can bypass some domain-based network "
     "filtering, but it does not hide DNS queries or destination IP addresses "
     "and makes TLS traffic unusual and potentially recognizable. Some "
     "middleboxes and TLS endpoints mishandle this behavior and may become "
     "inaccessible. Ripple flag.",
     kOsAll, FEATURE_VALUE_TYPE(net::features::kRippleSplitClientHello)},
    {"no-proxy-server", "Ignore system proxy",
     "Ignores system proxy settings and always connects directly. This may "
     "prevent access to networks that require a proxy. Ripple flag.",
     kOsAll, SINGLE_VALUE_TYPE(switches::kNoProxyServer)},
    // ui
    {ripple::kRippleNativeFrameMaterialsCommandLine, "Native frame materials",
     "Enables an option to apply native materials to the browser frame "
     "surfaces. May cause UI clarity issues. Ripple flag.",
     kOsMac, FEATURE_VALUE_TYPE(features::kRippleNativeFrameMaterials)},
    {ripple::kRippleHidePageActionsCommandLine, "Hide all page actions",
     "Hides all page actions at the end of address bar. This includes: "
     "bookmark star, page zoom, PWA install/open, local file access, and more. "
     "Important actions and indicators will be missing. Ripple flag.",
     kOsDesktop, FEATURE_VALUE_TYPE(features::kRippleHidePageActions)},
    {ripple::kRippleUnifiedTabStripCommandLine,
     "Scrollable horizontal tab strip",
     "Enables the unified tab strip, which scrolls horizontal tabs when they "
     "overflow instead of shrinking them further. Also lets you pin and unpin "
     "tabs by dragging them. Ripple flag.",
     kOsDesktop, FEATURE_VALUE_TYPE(tabs::kTabStripUnification)},
    // ripple
    {ripple::kRippleSidebarFlagName, "Ripple sidebar",
     "Arc/Zen style vertical sidebar: starts new profiles in the vertical "
     "layout and adds a Spaces switcher, a Clear button and a new-space "
     "button to the sidebar footer. Spaces need #tab-groups-focusing. Ripple "
     "flag.",
     kOsDesktop, FEATURE_VALUE_TYPE(ripple::kRippleSidebar)},
    {ripple::kRippleOmniboxAdblockFlagName, "Ripple address bar content blocker",
     "Shows uBlock Origin as a themed icon at the right end of the address "
     "bar, with a blocked-request counter, instead of as a toolbar "
     "extension. Ripple flag.",
     kOsDesktop, FEATURE_VALUE_TYPE(ripple::kRippleOmniboxAdblock)},
    // platform
#if BUILDFLAG(IS_LINUX)
    {ripple::kMiddleClickPasteEnabledCommandLine, "Middle Click Paste",
     "Controls middle click paste functionality. Ripple flag.", kOsLinux,
     FEATURE_VALUE_TYPE(features::kMiddleClickPasteEnabled)},
#endif
#endif  // CHROME_BROWSER_RIPPLE_FLAG_ENTRIES_H_
