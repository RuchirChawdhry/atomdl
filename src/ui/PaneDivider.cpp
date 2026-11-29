#include "PaneDivider.h"
#include "../app/MainFrame.h"
#include "../../resources/resource.h"

BEGIN_MESSAGE_MAP(PaneDivider, CStatic)
    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONUP()
    ON_WM_MOUSEMOVE()
    ON_WM_SETCURSOR()
END_MESSAGE_MAP()

bool PaneDivider::CreateDivider(CWnd* parent)
{
    return Create(L"", WS_CHILD | WS_VISIBLE | SS_NOTIFY | SS_ETCHEDVERT,
                  CRect(0, 0, 0, 0), parent, IDC_SPLITTER) != FALSE;
}

void PaneDivider::OnLButtonDown(UINT, CPoint)
{
    SetCapture();
}

void PaneDivider::OnLButtonUp(UINT, CPoint)
{
    if (GetCapture() == this)
        ReleaseCapture();
}

void PaneDivider::OnMouseMove(UINT, CPoint point)
{
    if (GetCapture() != this)
        return;
    ClientToScreen(&point);
    GetParent()->ScreenToClient(&point);
    static_cast<MainFrame*>(GetParent())->ResizeSidebar(point.x);
}

BOOL PaneDivider::OnSetCursor(CWnd*, UINT, UINT)
{
    ::SetCursor(::LoadCursor(nullptr, IDC_SIZEWE));
    return TRUE;
}
