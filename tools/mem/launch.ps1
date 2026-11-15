# Starts a packaged Waybill with an interface script, optionally inside a Windows job object that caps its memory,
# and waits for it. Used by tools/mem/run.sh.
#   -CommitCapGB  a hard cap on the process's committed memory (JOB_OBJECT_LIMIT_PROCESS_MEMORY): allocations past
#                 it fail, as they would with no page file left
#   -WsCapGB      a hard cap on its working set (JOB_OBJECT_LIMIT_WORKINGSET): the rest pages out, as on a machine
#                 with that much RAM free for the game
param([string]$Exe, [string]$Out, [string]$Script, [string]$Res = "1920x1080", [string]$Extra = "",
      [double]$CommitCapGB = 0, [double]$WsCapGB = 0, [int]$TimeoutSec = 1500)
$ErrorActionPreference = "Stop"
Add-Type -TypeDefinition @"
using System; using System.Runtime.InteropServices;
public static class WbJob {
  [StructLayout(LayoutKind.Sequential)] public struct BASIC { public long PerProcessUserTimeLimit, PerJobUserTimeLimit; public uint LimitFlags; public UIntPtr MinimumWorkingSetSize, MaximumWorkingSetSize; public uint ActiveProcessLimit; public UIntPtr Affinity; public uint PriorityClass, SchedulingClass; }
  [StructLayout(LayoutKind.Sequential)] public struct IO { public ulong a, b, c, d, e, f; }
  [StructLayout(LayoutKind.Sequential)] public struct EXT { public BASIC Basic; public IO Io; public UIntPtr ProcessMemoryLimit, JobMemoryLimit, PeakProcessMemoryUsed, PeakJobMemoryUsed; }
  [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr CreateJobObject(IntPtr a, string n);
  [DllImport("kernel32.dll")] public static extern bool SetInformationJobObject(IntPtr j, int c, ref EXT i, int l);
  [DllImport("kernel32.dll")] public static extern bool QueryInformationJobObject(IntPtr j, int c, ref EXT i, int l, IntPtr r);
  [DllImport("kernel32.dll")] public static extern bool AssignProcessToJobObject(IntPtr j, IntPtr p);
  public static IntPtr Make(double commitGB, double wsGB) {
    IntPtr j = CreateJobObject(IntPtr.Zero, null); EXT e = new EXT();
    if (commitGB > 0) { e.Basic.LimitFlags |= 0x100; e.ProcessMemoryLimit = (UIntPtr)(ulong)(commitGB * 1073741824.0); }
    if (wsGB > 0) { e.Basic.LimitFlags |= 0x1; e.Basic.MinimumWorkingSetSize = (UIntPtr)(ulong)(64 * 1048576); e.Basic.MaximumWorkingSetSize = (UIntPtr)(ulong)(wsGB * 1073741824.0); }
    if (!SetInformationJobObject(j, 9, ref e, Marshal.SizeOf(typeof(EXT)))) throw new Exception("SetInformationJobObject " + Marshal.GetLastWin32Error());
    return j; }
  public static ulong Peak(IntPtr j) { EXT e = new EXT(); QueryInformationJobObject(j, 9, ref e, Marshal.SizeOf(typeof(EXT)), IntPtr.Zero); return (ulong)e.PeakProcessMemoryUsed; }
}
"@
$rx, $ry = $Res -split "x"
$a = @("-RenderOffscreen", "-resx=$rx", "-resy=$ry", "-windowed", "-unattended", "-nosplash", "-nosound", "-log", "-abslog=$Out\Waybill.log", "-wbout=$Out", "-wbuiscript=$Script")
if ($Extra.Trim()) { $a += $Extra.Trim().Split(" ", [StringSplitOptions]::RemoveEmptyEntries) }
$t = Get-Date
$p = Start-Process $Exe -ArgumentList $a -PassThru
$job = [IntPtr]::Zero
if ($CommitCapGB -gt 0 -or $WsCapGB -gt 0) {
  $job = [WbJob]::Make($CommitCapGB, $WsCapGB)
  if (-not [WbJob]::AssignProcessToJobObject($job, $p.Handle)) { "job: assign failed"; } else { "job: commit cap $CommitCapGB GB, working set cap $WsCapGB GB" }
}
if (-not $p.WaitForExit($TimeoutSec * 1000)) { $p.Kill(); "TIMEOUT: killed" }
"run: " + [int]((Get-Date) - $t).TotalSeconds + " s, exit " + $p.ExitCode
if ($job -ne [IntPtr]::Zero) { "job: peak commit " + [int]([WbJob]::Peak($job) / 1MB) + " MB" }
