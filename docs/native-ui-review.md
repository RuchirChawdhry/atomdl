# Native UI review: v0.2.1

## Observations

The v0.2 screenshots showed legacy beveled headers, segmented progress, inconsistent toolbar images, excessive toolbar spacing, generic document icons, clipped primary columns and an unlabeled category pane.

The first experiment enabled the Common Controls v6 assembly. The before and after images show that themed headers, tree selection and progress rendering changed. No custom renderer was necessary.

- [Original main screenshot](https://github.com/RuchirChawdhry/atomdl/blob/9527d29a43c1cb1eb740d09458c8dd6ba9aef0c7/screenshots/04-main.png)
- [Current screenshots](../screenshots/)
- [Windows tests for the UI corrections](https://github.com/RuchirChawdhry/atomdl/actions/runs/46274170381): 7 passed.
- [Screenshot CI](https://github.com/RuchirChawdhry/atomdl/actions/runs/46274170356): 14 PNGs captured and published.

## References

- [Microsoft Visual C++ samples](https://github.com/microsoft/VCSamples), Feature Pack: Explorer, RebarTest, StatusBarDemo, VisualStudioDemo, NewControls. Explorer explicitly declares the Common Controls v6 dependency in StdAfx.h and selects the Windows visual manager in MainFrm.cpp.
- [MFC application wizard](https://learn.microsoft.com/en-us/cpp/mfc/reference/advanced-features-mfc-application-wizard)
- [Enable Common Controls v6](https://learn.microsoft.com/en-us/windows/win32/sbscs/enabling-updated-common-controls-visual-styles-and-themes)
- [MFC visual managers](https://learn.microsoft.com/en-us/cpp/mfc/visualization-manager)
- [Explorer control theme](https://learn.microsoft.com/en-us/windows/win32/api/uxtheme/nf-uxtheme-setwindowtheme)
- [Native toolbar appearance](https://learn.microsoft.com/en-us/cpp/mfc/customizing-the-appearance-of-a-toolbar-control)
- [MFC status bar progress](https://learn.microsoft.com/en-us/archive/msdn-magazine/2003/january/c-q-a-progress-indicator-in-the-status-bar-international-ui-terms)
- [WinMerge screenshots](https://winmerge.org/screenshots/)
- [IDM interface](https://www.internetdownloadmanager.com/support/using_idm/using_idm.html)
- [TortoiseGit screenshots](https://tortoisegit.org/about/screenshots/)
- [Microsoft MFCMAPI](https://github.com/microsoft/mfcmapi)
- Windows Event Viewer and eMule as additional layout references.

## Decisions

- Keep CFrameWnd, CToolBar, CTreeCtrl, CListCtrl, CStatusBar and CProgressCtrl. Do not add a different UI framework or custom drawing.
- Activate Common Controls v6 and apply the system message font. Apply the Explorer theme to the list and tree.
- Show seven primary columns by default. Keep Date added and URL available in the Columns command. Use native header sort indicators and Shell file-type images.
- Place demonstration progress inside the status bar. Hide it on ordinary empty startup.
- Add a native category caption and restore root expansion.
- Load 24-pixel and 16-pixel original bitmap strips through native MFC TOOLBAR resources. Keep backend actions disabled.
- Keep application messaging unchanged.

## Remaining visual checks

The main, empty and maximized screenshots were visually inspected after the toolbar changes. CI runs on Windows Server 2022. Inspect the application on Windows 11 and at high DPI before claiming those environments are verified. Application branding and a dedicated window icon remain separate work.

## v0.6.5 — Windows-native icon sources

Research: [Windows system icons](https://learn.microsoft.com/en-us/windows/win32/menurc/about-icons), [SHGetStockIconInfo](https://learn.microsoft.com/en-us/windows/win32/api/shellapi/nf-shellapi-shgetstockiconinfo), [Segoe Fluent Icons](https://learn.microsoft.com/en-us/windows/apps/design/iconography/segoe-fluent-icons-font), [Segoe MDL2 Assets](https://learn.microsoft.com/en-us/windows/apps/design/iconography/segoe-ui-symbol-font), [MFC toolbar image lists](https://learn.microsoft.com/en-us/cpp/mfc/using-image-lists-in-a-toolbar-control), and [IDM toolbar commands](https://www.internetdownloadmanager.com/support/make_toolbar.html).

Use installed Segoe Fluent Icons when available, otherwise Segoe MDL2 Assets. Rasterize the actual Windows glyphs through GDI GetGlyphOutlineW into alpha HICONs at 24/16 pixels; native CToolBarCtrl and CTreeCtrl draw the images. Separate enabled and disabled image lists use COLOR_BTNTEXT and COLOR_GRAYTEXT; the tree uses COLOR_WINDOWTEXT. No Direct2D, SVG, bundled font, custom glyph geometry or third-party dependencies. The list retains SHGetFileInfo shell file-type icons. The old toolbar bitmap resources are no longer loaded.

| Command | Windows glyph | Code |
| --- | --- | --- |
| Add URL | Link | E71B |
| Start | Play | E768 |
| Pause | Pause | E769 |
| Stop | Stop | E71A |
| Retry | Sync | E895 |
| Remove | Delete | E74D |
| Open folder | FolderOpen | E838 |
| Categories | OpenPane | E8A0 |
| Columns | ViewAll | E8A9 |
| Refresh | Refresh | E72C |
| Settings | Settings | E713 |

Category icons: Download E896, Stopwatch E916, Play E768, Pause E769, Completed E930, Warning E7BA, Cancel E711. Command IDs, labels, enablement and native controls are unchanged. The interface test inspects all normal and disabled image lists for the expected counts, sizes and nonempty alpha pixels; existing screenshots exercise rendering in the application. This verifies fixed 96-DPI design sizes, not per-monitor DPI scaling or theme changes on Windows 11.

## v0.6.6 — classic Visual Studio 2008 appearance

Use `CMFCVisualManagerVS2008` through `CMFCVisualManager::SetDefaultManager` before constructing the frame. This class is used in Microsoft's [TouchDemo MFC sample](https://github.com/microsoft/VCSamples/blob/master/VC2010Samples/MFC/WindowsTouch/TouchDemo/MainFrm.cpp). The [Visual C++ 2008 Feature Pack](https://learn.microsoft.com/en-us/archive/msdn-magazine/2008/may/beef-up-windows-apps-with-the-visual-c-2008-feature-pack) introduced the enhanced frame and control bars.

Migrate CWinApp/CFrameWnd to CWinAppEx/CFrameWndEx, CToolBar to CMFCToolBar, and CStatusBar to CMFCStatusBar. Use native docking layout for the bars and retain the existing menu resource and native HMENU (including current menu automation). Restore the project's earlier colored bitmap strips for the period-appropriate toolbar artwork; these are existing project assets, not extracted Windows XP icons. Keep system file icons and distinct category glyphs from v0.6.5. Use Tahoma and classic common-control borders and list/tree/header themes with denser tree rows. No custom visual manager, Direct2D or OS-wide theme changes. The actual OS nonclient title bar remains Windows-managed; this is an XP-era application appearance, not Windows XP compatibility.

The interface test verifies the exact visual manager runtime class, locked toolbar image sizes, button counts, category icons, sorting/filtering, and sidebar visibility. Existing UI and screenshot CI cover the new control bars. The appearance requires visual inspection of generated screenshots; no Windows 11 or high-DPI verification is claimed.

### Toolbar layout correction

The first v0.6.6 screenshot showed labels overlapping images and overly wide controls. The old fixed whole-button dimensions were passed as the MFC locked image-cell dimensions. MFC adds text sizing itself. Use 31×30 for 24×24 main images and 23×22 for 16×16 secondary images. EnableTextLabels(TRUE) makes the primary toolbar use the native image-above-label layout; the secondary toolbar uses compact image-left/text-right layout. Verify native button flags, image-cell dimensions and measured button bounds in the interface test. See [CMFCToolBar::EnableTextLabels](https://learn.microsoft.com/en-us/cpp/mfc/reference/cmfctoolbar-class#enabletextlabels) and SetLockedSizes. Visual acceptance remains separate from functional CI.

### Direct OS icon resources (supersedes bitmap strips and icon fonts)

Remove toolbar bitmap resources and glyph rasterization. Load HICONs from installed Windows via SHGetStockIconInfo and SHDefExtractIconW (explicit dimensions; Shell resolves current DLL/MUN resources). For classic run/suspend/stop, try shell32 resource IDs 25/26/338, with named stock fallbacks; those private IDs are not guaranteed across OS builds. Use native 32×32 primary and 16×16 secondary/category icons. CMFCToolBarImages::AddIcon(TRUE) ingests alpha icons directly into MFC's internal image well. Lock the size and do not scale small toolbar artwork. No bundled bitmap strips, icon fonts or custom icon drawing. Verify image count, source dimensions, actual 32bpp image well and nonempty transparent pixels in each cell. A visual review of the normal/disabled toolbar in screenshot output remains mandatory. The stock alternatives for some commands are semantic approximations rather than dedicated playback icons.

References: [About Icons](https://learn.microsoft.com/en-us/windows/win32/menurc/about-icons), [SHGetStockIconInfo](https://learn.microsoft.com/en-us/windows/win32/api/shellapi/nf-shellapi-shgetstockiconinfo), [SHDefExtractIcon](https://learn.microsoft.com/en-us/windows/win32/api/shlobj_core/nf-shlobj_core-shdefextracticonw), [CMFCToolBarImages](https://learn.microsoft.com/en-us/cpp/mfc/reference/cmfctoolbarimages-class).

### Reference-driven classic toolbars

The five supplied references show compact 16px icons, close spacing, native grip/gradient chrome, separators between related commands, no persistent per-command labels, and standard menu/tooltip access. Supersede the earlier large download-button treatment: both command bars now use 16px OS HICONs, 23×22 base cells, and icon-only native MFC buttons. Preserve meaningful labels in metadata and command resource tooltips. Group Add URL, transfer operations, and file operations with native separators; group Settings separately on the view bar. Keep the VS2008 visual manager and native status bar/list/tree. Remove the incorrect shell32 26 resource mapping (old logoff) for Pause; use the stock slow-file icon until an appropriate native pause resource is verified. Private resource ID choices for start/retry/stop remain OS-build dependent and require visual review. Fix the C++23 SIZE/CSize comparison compilation error in the new image-well test by comparing dimensions explicitly.

### Framework and screenshot workflow

Use Microsoft's [MFC class reference](https://learn.microsoft.com/en-us/cpp/mfc/reference/mfc-classes?view=msvc-170), [class library overview](https://learn.microsoft.com/en-us/cpp/mfc/class-library-overview?view=msvc-170), and [hierarchy chart](https://learn.microsoft.com/en-us/cpp/mfc/hierarchy-chart?view=msvc-170) as the reference set for selecting native framework classes. The overview distinguishes command routing, frame/view architecture, controls and control bars, drawing, and other class families. Prefer framework functionality over custom painting or layout where available.

Screenshot capture now uses WinApp CLI v0.8.0 through the same pinned setup action and screen-region command as [browser-test](https://github.com/RuchirChawdhry/browser-test/blob/main/ci/Get-Screenshot.ps1). The C++ harness only drives scenarios (including ESENT fixtures, native IPC, BITS, selection and menus), resolves HWNDs, and invokes WinApp. Remove PrintWindow, BitBlt and GDI+ PNG encoding from the harness. There is no custom capture fallback. Set ATOMDL_WINAPP to the installed winapp.exe for standalone scenario execution; captureAll.ps1 resolves this automatically. The first preview is uploaded before the remaining suite.

### Integrated menu bar and category state icons

Replace the separate nonclient Win32 menu with CMFCMenuBar, attached to CFrameWndEx using the existing menu resource. Dock it above the two compact toolbars and disable recently-used filtering. Menu commands and accelerators are unchanged. Verify five top-level entries in the MFC menu and removal of the old nonclient menu; use Alt+F/Alt+D through the normal message pump for screenshot scenarios. Native context menus are still supported by the capture harness. WinApp remains the exclusive capture engine.

Select installed Windows MMC task symbols for queued (clock, mmcndmgr index 69), downloading (green refresh/sync arrows, index 77), and paused (two pause bars, index 74); completed uses the Shell green check circle candidate (shell32 index 173). These ordinal mappings are based on [MMC icon index](https://v1r.eu/url/img/mmcndmgr_index.png) and [Shell icon index](https://github.com/TobinCavanaugh/WindowsIcons); they can vary by OS build and must be checked in the new WinApp screenshots. The Download toolbar also uses the MMC play/pause/stop/retry symbols. No external assets or custom graphics.

### WinApp capture mode correction

Use the default window-targeted capture for normal windows and dialogs. The previous unconditional `--capture-screen` captures a desktop region, including the surrounding resize border or background. Only menu/context-menu scenarios request the screen mode to preserve overlays. Log the exact WinApp command in CI. Do not crop the PNG or use a custom renderer. See [WinApp UI automation](https://github.com/microsoft/winappCli/blob/main/docs/ui-automation.md). Verify the resulting preview before claiming the border is gone.
