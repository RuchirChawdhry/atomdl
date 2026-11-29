#pragma once
#include <afxwin.h>
#include <afxcmn.h>

enum class Category { All, Queued, Downloading, Paused, Completed, Failed, Cancelled };

class CategoryTree final : public CTreeCtrl
{
public:
    bool CreateTree(CWnd* parent);
    Category Selected() const;

private:
    CImageList icons;
};
