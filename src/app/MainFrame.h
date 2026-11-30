#pragma once
#include <afxwin.h>
#include <afxframewndex.h>
#include <afxmenubar.h>
#include <afxcmn.h>
#include <cstdint>
#include <map>
#include <optional>
#include <bits.h>
#include "../ui/DownloadList.h"
#include "../ui/DownloadToolbar.h"
#include "../ui/ViewToolbar.h"
#include "../ui/StatusBar.h"
#include "../ui/CategoryTree.h"
#include "../ui/PaneDivider.h"
#include "../ipc/StorageProtocol.h"
#include "WindowProperties.h"

class MainFrame final : public CFrameWndEx
{
public:
    bool CreateControls(bool demonstration = false);
    void RecalcLayout(BOOL notify = TRUE) override;
    void ResizeSidebar(int width);
    BOOL PreTranslateMessage(MSG* message) override;
    void ApplyProgress(std::uint32_t progress);
    bool HasProgress(std::uint32_t progress) const;
    bool TestInterface();
    void ApplyCatalogEvent(const ipc::CatalogEvent& event);
    void ConnectCatalog(const std::wstring& slot, bool enableBits = false);
    int AdvanceCatalogTest();
    void PublishEndpoints();
    void SetStateObserver(const std::wstring& slot) { stateObserver.emplace(slot.c_str()); }

protected:
    afx_msg void OnContextMenu(CWnd* window, CPoint point);
    afx_msg void OnSelectionChanged(NMHDR*, LRESULT* result);
    afx_msg void OnCategoryChanged(NMHDR* header, LRESULT* result);
    afx_msg void OnColumnClick(NMHDR* header, LRESULT* result);
    afx_msg void OnToggleBar(UINT id);
    afx_msg void OnUpdateBar(CCmdUI* command);
    afx_msg void OnRefresh();
    afx_msg void OnColumns();
    afx_msg void OnStart();
    afx_msg void OnPause();
    afx_msg void OnStop();
    afx_msg void OnRetry();
    afx_msg void OnOpenFile();
    afx_msg void OnOpenFolder();
    afx_msg void OnProperties();
    void ShowProperties(const std::wstring& details);
    afx_msg void OnPriority(UINT id);
    afx_msg void OnUpdatePriority(CCmdUI* command);
    void SendSelected(ipc::StorageOp operation);
    afx_msg void OnAddUrl();
    afx_msg void OnRemove();
    afx_msg void OnUpdateBackend(CCmdUI* command);
    afx_msg void OnQuit();
    afx_msg void OnAbout();
    afx_msg void OnTransferInspector();
    afx_msg void OnDestroy();
    afx_msg void OnSize(UINT type, int width, int height);
    DECLARE_MESSAGE_MAP()

private:
    void InsertCatalogRecord(const storage::DownloadRecord& record);
    int catalogTestStage = 0;
    DWORD_PTR catalogTestNewId = 0;
    struct RateSample { std::int64_t bytes = 0; std::int64_t timestamp = 0; double rate = 0; };
    std::map<std::int32_t, RateSample> rates;
    DownloadRecord FormatCatalogRecord(const storage::DownloadRecord& record);
    void UpdateTransferSpeed();
    std::optional<storage::DownloadRecord> SelectedRecord() const;
    bool CanCommand(UINT id) const;
    void RequestCatalog();
    void SendStorage(const ipc::StorageCommand& command);
    std::wstring storageSlot;
    std::optional<ipc::DatagramSender> storageSender;
    bool bitsEnabled = false;
    std::map<std::int32_t, storage::DownloadRecord> catalogRecords, incomingRecords;
    ipc::CatalogQuery catalogQuery;
    std::vector<DownloadRecord> incoming;
    bool receivingCatalog = false;
    std::uint32_t incomingTotal = 0;
    std::uint32_t incomingActive = 0;
    void PublishNativeState();
    void NotifyNativeState();
    std::optional<ipc::DatagramSender> stateObserver;
    bool propertiesReady = false;
    atoms::WindowProperties nativeProperties;
    void LayoutContent();
    void ApplySystemAppearance();
    CWnd* BarForCommand(UINT id);
    CFont systemFont;
    CMFCMenuBar menuBar;
    DownloadToolbar downloadToolbar;
    ViewToolbar viewToolbar;
    StatusBar statusBar;
    CStatic categoryCaption;
    CategoryTree categories;
    PaneDivider divider;
    int sidebarWidth = 180;
    DownloadList downloads;
};
