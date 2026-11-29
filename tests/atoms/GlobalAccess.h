#pragma once
#include "Atom.h"
#include <iostream>

inline int GlobalExperimentAccess()
{
    const DWORD error = atoms::GlobalAccessError();
    if (!error) return 0;
    std::cout << "global_atom_access_error=" << error << '\n';
    return error == ERROR_ACCESS_DENIED ? 77 : 1;
}
