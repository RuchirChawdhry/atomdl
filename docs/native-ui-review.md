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
