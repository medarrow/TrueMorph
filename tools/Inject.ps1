# Loads a DLL into a running 32-bit WoW process (LoadLibraryA in a remote thread).
# Run with the 32-bit PowerShell (SysWOW64) so kernel32's LoadLibraryA address matches the target's.
param([Parameter(Mandatory)][int]$ProcessId, [Parameter(Mandatory)][string]$Dll)
if ([IntPtr]::Size -ne 4) { throw "run me with C:\Windows\SysWOW64\WindowsPowerShell\v1.0\powershell.exe" }
$Dll = (Resolve-Path $Dll).Path
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices; using System.Text;
public static class Inj {
  [DllImport("kernel32", SetLastError=true)] public static extern IntPtr OpenProcess(uint a, bool i, int pid);
  [DllImport("kernel32", SetLastError=true)] public static extern IntPtr VirtualAllocEx(IntPtr h, IntPtr a, uint s, uint t, uint p);
  [DllImport("kernel32", SetLastError=true)] public static extern bool WriteProcessMemory(IntPtr h, IntPtr a, byte[] b, uint s, out IntPtr w);
  [DllImport("kernel32", SetLastError=true)] public static extern IntPtr CreateRemoteThread(IntPtr h, IntPtr a, uint s, IntPtr f, IntPtr p, uint c, IntPtr id);
  [DllImport("kernel32", SetLastError=true)] public static extern uint WaitForSingleObject(IntPtr h, uint ms);
  [DllImport("kernel32", SetLastError=true)] public static extern bool GetExitCodeThread(IntPtr h, out uint c);
  [DllImport("kernel32", CharSet=CharSet.Ansi)] public static extern IntPtr GetProcAddress(IntPtr m, string n);
  [DllImport("kernel32", CharSet=CharSet.Ansi)] public static extern IntPtr GetModuleHandleA(string n);
  [DllImport("kernel32")] public static extern bool CloseHandle(IntPtr h);
}
'@
$h = [Inj]::OpenProcess(0x043A, $false, $ProcessId)   # CREATE_THREAD|VM_OPERATION|VM_WRITE|VM_READ|QUERY_INFORMATION
if ($h -eq [IntPtr]::Zero) { throw "OpenProcess failed: $([Runtime.InteropServices.Marshal]::GetLastWin32Error())" }
$bytes = [Text.Encoding]::ASCII.GetBytes($Dll + [char]0)
$mem = [Inj]::VirtualAllocEx($h, [IntPtr]::Zero, [uint32]$bytes.Length, 0x3000, 0x04)
$w = [IntPtr]::Zero
if (-not [Inj]::WriteProcessMemory($h, $mem, $bytes, [uint32]$bytes.Length, [ref]$w)) { throw "WriteProcessMemory failed" }
$ll = [Inj]::GetProcAddress([Inj]::GetModuleHandleA("kernel32.dll"), "LoadLibraryA")
$t = [Inj]::CreateRemoteThread($h, [IntPtr]::Zero, 0, $ll, $mem, 0, [IntPtr]::Zero)
if ($t -eq [IntPtr]::Zero) { throw "CreateRemoteThread failed: $([Runtime.InteropServices.Marshal]::GetLastWin32Error())" }
[void][Inj]::WaitForSingleObject($t, 10000)
$code = 0; [void][Inj]::GetExitCodeThread($t, [ref]$code)
"LoadLibraryA returned 0x{0:X8} (0 = failed)" -f $code
[void][Inj]::CloseHandle($t); [void][Inj]::CloseHandle($h)
