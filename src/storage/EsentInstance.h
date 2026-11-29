#pragma once
#include <windows.h>
#include <esent.h>

class EsentInstance final
{
public:
    EsentInstance();
    ~EsentInstance();
    EsentInstance(const EsentInstance&) = delete;
    EsentInstance& operator=(const EsentInstance&) = delete;

    void Start();
    void Stop();
    JET_INSTANCE Handle() const { return instance; }

private:
    JET_INSTANCE instance = JET_instanceNil;
};
