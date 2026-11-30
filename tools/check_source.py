"""Check AtomDL's platform-independent build/resource contracts."""
import re
import sys
from pathlib import Path


def check(root: Path) -> list[str]:
    errors = []
    cmake = (root / 'CMakeLists.txt').read_text(encoding='utf-8-sig')
    rc = (root / 'resources/AtomDL.rc').read_text(encoding='utf-8-sig')
    header = (root / 'resources/resource.h').read_text(encoding='utf-8-sig')
    frame = (root / 'src/app/MainFrame.h').read_text(encoding='utf-8-sig')
    definitions = dict(re.findall(r'^\s*#define\s+(ID\w+)\s+(0x[0-9A-Fa-f]+|\d+)\s*$', header, re.M))
    numbers = {}
    for name, value in definitions.items():
        number = int(value, 0)
        if number in numbers:
            errors.append(f'Duplicate resource ID: {name} and {numbers[number]} = {number}')
        numbers[number] = name
    references = set(re.findall(r'\b(?:IDR_|IDD_|IDC_|ID_)[A-Z0-9_]+\b', rc))
    for name in sorted(references - definitions.keys()):
        errors.append(f'Undefined application resource: {name}')
    if re.search(r'set\(CMAKE_MFC_FLAG\s+1\)', cmake) and 'CMFCMenuBar' in frame:
        for name in ('afxres.rc', 'afxribbon.rc'):
            if not re.search(r'^\s*#include\s+[<"]' + re.escape(name) + r'[>"]', rc, re.M):
                errors.append(f'Static MFC menu bar requires framework resource: {name}')
    version = re.search(r'project\(AtomDL VERSION (\d+\.\d+\.\d+)', cmake)
    if version:
        for name in ('FileVersion', 'ProductVersion'):
            if f'VALUE "{name}", "{version[1]}"' not in rc:
                errors.append(f'{name} differs from CMake version {version[1]}')
    return errors


if __name__ == '__main__':
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[1]
    problems = check(root)
    for problem in problems:
        print(problem, file=sys.stderr)
    if problems:
        sys.exit(1)
    print('Source resource checks passed')
