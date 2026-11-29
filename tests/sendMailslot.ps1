param([Parameter(Mandatory)][string]$Slot)

Add-Type @'
using System;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

public static class Mailslot {
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    public static extern SafeFileHandle CreateFileW(string name, uint access,
        uint share, IntPtr security, uint disposition, uint flags, IntPtr template);

    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern bool WriteFile(SafeFileHandle handle, byte[] buffer,
        uint length, out uint written, IntPtr overlapped);
}
'@

$handle = [Mailslot]::CreateFileW($Slot, 0x40000000, 1, [IntPtr]::Zero, 3, 0x80, [IntPtr]::Zero)
if ($handle.IsInvalid) { throw [ComponentModel.Win32Exception]::new([Runtime.InteropServices.Marshal]::GetLastWin32Error()) }
try {
    $data = [Text.Encoding]::ASCII.GetBytes('AtomDL-PowerShell')
    [uint32]$written = 0
    if (-not [Mailslot]::WriteFile($handle, $data, $data.Length, [ref]$written, [IntPtr]::Zero)) {
        throw [ComponentModel.Win32Exception]::new([Runtime.InteropServices.Marshal]::GetLastWin32Error())
    }
    if ($written -ne $data.Length) { throw "Incomplete write: $written" }
} finally {
    $handle.Dispose()
}
