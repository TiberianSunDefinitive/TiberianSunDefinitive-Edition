<#
  Isolation library for run_isolated.ps1 (dot-source it). Nothing here changes the owner's desktop.

  SunIso.Native   CreateDesktop / CreateProcess on that desktop / job object (closes everything it started),
                  desktop-name query, graceful window close on the private desktop only.
  SunIso.Endpoint READ-ONLY view of the default audio endpoint (mute and master volume). It has no setter.
  SunIso.AppMute  mutes ONLY audio sessions whose process id is one of ours (ISimpleAudioVolume per session),
                  with read-back. Never touches the endpoint.
  SunIso.Watcher  samples every 200 ms what the owner would notice: foreground window, cursor position, cursor
                  clip rectangle, cursor visibility, any window of ours on the owner's desktop, endpoint mute
                  and volume, and the desktop each process of ours is attached to (read per process). It records
                  process NAMES only, never window titles. A violation is only what can be attributed to the
                  test (see the comment above the class); a hidden cursor with every process of ours on the
                  private desktop and another process in front is recorded as owner activity, not a violation.

  The inner scripts (run_bench.ps1, run_soak.ps1 and any script given to run_isolated.ps1 -Kind script) call
  Assert-IsolatedDesktop first and refuse to run anywhere else.
#>
. (Join-Path $PSScriptRoot '..\paths.ps1')
if (-not ('SunIso.Native' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
namespace SunIso {

  public static class Native {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct STARTUPINFO {
      public int cb; public string lpReserved; public string lpDesktop; public string lpTitle;
      public int dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
      public short wShowWindow, cbReserved2; public IntPtr lpReserved2; public IntPtr hStdInput, hStdOutput, hStdError;
    }
    [StructLayout(LayoutKind.Sequential)]
    struct PROCESS_INFORMATION { public IntPtr hProcess, hThread; public int dwProcessId, dwThreadId; }
    [StructLayout(LayoutKind.Sequential)]
    struct SECURITY_ATTRIBUTES { public int nLength; public IntPtr lpSecurityDescriptor; public int bInheritHandle; }
    [StructLayout(LayoutKind.Sequential)]
    struct JOBOBJECT_BASIC_LIMIT_INFORMATION {
      public long PerProcessUserTimeLimit, PerJobUserTimeLimit; public int LimitFlags; public UIntPtr MinimumWorkingSetSize, MaximumWorkingSetSize;
      public int ActiveProcessLimit; public UIntPtr Affinity; public int PriorityClass, SchedulingClass;
    }
    [StructLayout(LayoutKind.Sequential)]
    struct IO_COUNTERS { public ulong a, b, c, d, e, f; }
    [StructLayout(LayoutKind.Sequential)]
    struct JOBOBJECT_EXTENDED_LIMIT_INFORMATION {
      public JOBOBJECT_BASIC_LIMIT_INFORMATION Basic; public IO_COUNTERS Io;
      public UIntPtr ProcessMemoryLimit, JobMemoryLimit, PeakProcessMemoryUsed, PeakJobMemoryUsed;
    }
    delegate bool EnumProc(IntPtr hwnd, IntPtr lparam);

    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)] static extern IntPtr CreateDesktopW(string name, string device, IntPtr devmode, int flags, uint access, IntPtr sa);
    [DllImport("user32.dll", SetLastError = true)] static extern bool CloseDesktop(IntPtr h);
    [DllImport("user32.dll", SetLastError = true)] static extern IntPtr GetThreadDesktop(int tid);
    [DllImport("kernel32.dll", EntryPoint = "SetLastError")] static extern void ClearLastError(uint code);
    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)] static extern bool GetUserObjectInformationW(IntPtr h, int index, StringBuilder info, int len, out int needed);
    [DllImport("user32.dll")] static extern bool EnumDesktopWindows(IntPtr desktop, EnumProc proc, IntPtr lparam);
    [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr hwnd, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] static extern int GetWindowThreadProcessId(IntPtr hwnd, out int pid);
    [DllImport("kernel32.dll")] static extern int GetCurrentThreadId();
    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    static extern bool CreateProcessW(string app, StringBuilder cmd, IntPtr pa, IntPtr ta, bool inherit, uint flags, IntPtr env, string cwd, ref STARTUPINFO si, out PROCESS_INFORMATION pi);
    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    static extern IntPtr CreateFileW(string name, uint access, uint share, ref SECURITY_ATTRIBUTES sa, uint disp, uint flags, IntPtr template);
    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)] static extern IntPtr CreateJobObjectW(IntPtr sa, string name);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool SetInformationJobObject(IntPtr job, int cls, ref JOBOBJECT_EXTENDED_LIMIT_INFORMATION info, int len);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool AssignProcessToJobObject(IntPtr job, IntPtr proc);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool QueryInformationJobObject(IntPtr job, int cls, IntPtr info, int len, out int ret);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool TerminateJobObject(IntPtr job, uint code);
    [DllImport("kernel32.dll", SetLastError = true)] static extern int ResumeThread(IntPtr t);
    [DllImport("kernel32.dll")] static extern uint WaitForSingleObject(IntPtr h, uint ms);
    [DllImport("kernel32.dll")] static extern bool GetExitCodeProcess(IntPtr h, out uint code);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);

    // Process NAME only (never a window title). "pid<N>" when it cannot be read.
    public static string ProcName(int pid) {
      if (pid <= 0) return "none";
      try { return System.Diagnostics.Process.GetProcessById(pid).ProcessName; } catch (Exception) { return "pid" + pid; }
    }

    // The desktop name of every thread of a process, read from the system now (not assumed from how it was started).
    // Returns the distinct names joined by "|", or "unknown" when none could be read.
    public static string ProcessDesktops(int pid) {
      HashSet<string> names = new HashSet<string>();
      try {
        foreach (System.Diagnostics.ProcessThread t in System.Diagnostics.Process.GetProcessById(pid).Threads) {
          ClearLastError(0); IntPtr d = GetThreadDesktop(t.Id);
          if (d == IntPtr.Zero) { if (Marshal.GetLastWin32Error() == 5) names.Add("<access denied: a thread of this process is attached to a desktop that is not ours>"); continue; }
          int need; StringBuilder sb = new StringBuilder(256);
          if (GetUserObjectInformationW(d, 2, sb, 512, out need)) names.Add(sb.ToString());
        }
      } catch (Exception) { }
      if (names.Count == 0) return "unknown";
      List<string> l = new List<string>(names); l.Sort(); return string.Join("|", l.ToArray());
    }

    public static string CurrentDesktopName() {
      IntPtr d = GetThreadDesktop(GetCurrentThreadId()); int need;
      StringBuilder sb = new StringBuilder(256);
      return GetUserObjectInformationW(d, 2 /*UOI_NAME*/, sb, 512, out need) ? sb.ToString() : "";
    }

    public static IntPtr MakeDesktop(string name) {
      // GENERIC_ALL on a new desktop of the interactive window station. It is not the input desktop,
      // so nothing on it receives the owner's keyboard or mouse and nothing on it covers the owner's screen.
      IntPtr d = CreateDesktopW(name, null, IntPtr.Zero, 0, 0x10000000, IntPtr.Zero);
      if (d == IntPtr.Zero) throw new Exception("CreateDesktop failed: " + Marshal.GetLastWin32Error());
      return d;
    }
    public static void DropDesktop(IntPtr d) { if (d != IntPtr.Zero) CloseDesktop(d); }

    public static IntPtr MakeJob() {
      IntPtr job = CreateJobObjectW(IntPtr.Zero, null);
      if (job == IntPtr.Zero) throw new Exception("CreateJobObject failed");
      JOBOBJECT_EXTENDED_LIMIT_INFORMATION info = new JOBOBJECT_EXTENDED_LIMIT_INFORMATION();
      info.Basic.LimitFlags = 0x2000; // KILL_ON_JOB_CLOSE: nothing outlives this process
      if (!SetInformationJobObject(job, 9, ref info, Marshal.SizeOf(typeof(JOBOBJECT_EXTENDED_LIMIT_INFORMATION)))) throw new Exception("SetInformationJobObject failed");
      return job;
    }

    // Starts a process on the named desktop, inside the job, output to the log file. Returns the process handle.
    public static IntPtr Start(string commandLine, string cwd, string desktopPath, IntPtr job, string logFile, out int pid) {
      SECURITY_ATTRIBUTES sa = new SECURITY_ATTRIBUTES();
      sa.nLength = Marshal.SizeOf(typeof(SECURITY_ATTRIBUTES)); sa.bInheritHandle = 1;
      IntPtr log = CreateFileW(logFile, 0x40000000 /*GENERIC_WRITE*/, 3, ref sa, 2 /*CREATE_ALWAYS*/, 0x80, IntPtr.Zero);
      IntPtr nul = CreateFileW("NUL", 0x80000000 /*GENERIC_READ*/, 3, ref sa, 3, 0x80, IntPtr.Zero);
      STARTUPINFO si = new STARTUPINFO();
      si.cb = Marshal.SizeOf(typeof(STARTUPINFO));
      si.lpDesktop = desktopPath;
      si.dwFlags = 0x100 /*STARTF_USESTDHANDLES*/;
      si.hStdInput = nul; si.hStdOutput = log; si.hStdError = log;
      PROCESS_INFORMATION pi;
      // CREATE_SUSPENDED | CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT: put in the job before it runs one instruction.
      bool ok = CreateProcessW(null, new StringBuilder(commandLine), IntPtr.Zero, IntPtr.Zero, true, 0x4 | 0x08000000 | 0x400, IntPtr.Zero, cwd, ref si, out pi);
      int err = Marshal.GetLastWin32Error();
      CloseHandle(log); CloseHandle(nul);
      if (!ok) throw new Exception("CreateProcess failed: " + err);
      if (!AssignProcessToJobObject(job, pi.hProcess)) { TerminateProcessSafe(pi.hProcess); throw new Exception("AssignProcessToJobObject failed"); }
      ResumeThread(pi.hThread);
      CloseHandle(pi.hThread);
      pid = pi.dwProcessId;
      return pi.hProcess;
    }
    [DllImport("kernel32.dll")] static extern bool TerminateProcess(IntPtr h, uint code);
    static void TerminateProcessSafe(IntPtr h) { TerminateProcess(h, 1); }

    public static bool FileContains(string path, string ascii) {
      byte[] needle = Encoding.ASCII.GetBytes(ascii);
      using (System.IO.FileStream fs = System.IO.File.OpenRead(path)) {
        byte[] buf = new byte[4 * 1024 * 1024 + needle.Length]; int carry = 0, n;
        while ((n = fs.Read(buf, carry, 4 * 1024 * 1024)) > 0) {
          int total = carry + n;
          for (int i = 0; i <= total - needle.Length; i++) {
            if (buf[i] != needle[0]) continue;
            int k = 1; while (k < needle.Length && buf[i + k] == needle[k]) k++;
            if (k == needle.Length) return true;
          }
          carry = Math.Min(needle.Length - 1, total);
          Buffer.BlockCopy(buf, total - carry, buf, 0, carry);
        }
      }
      return false;
    }

    public static bool WaitExit(IntPtr proc, int ms) { return WaitForSingleObject(proc, (uint)ms) == 0; }
    public static int ExitCode(IntPtr proc) { uint c; GetExitCodeProcess(proc, out c); return unchecked((int)c); }
    public static void Close(IntPtr h) { if (h != IntPtr.Zero) CloseHandle(h); }
    public static void KillJob(IntPtr job) { TerminateJobObject(job, 1); }

    // Process ids currently in the job (the harness and everything it started).
    public static int[] JobPids(IntPtr job) {
      int size = 8 + 8 * 512; IntPtr buf = Marshal.AllocHGlobal(size); int ret;
      try {
        if (!QueryInformationJobObject(job, 3 /*BasicProcessIdList*/, buf, size, out ret)) return new int[0];
        int n = Marshal.ReadInt32(buf, 4); int[] r = new int[n];
        for (int i = 0; i < n; i++) r[i] = (int)Marshal.ReadIntPtr(buf, 8 + i * IntPtr.Size);
        return r;
      } finally { Marshal.FreeHGlobal(buf); }
    }

    // Asks every window on OUR desktop to close (WM_CLOSE). Windows of the owner's desktop are never enumerated.
    public static int CloseWindowsOnDesktop(IntPtr desktop, int[] pids) {
      int n = 0; HashSet<int> set = new HashSet<int>(pids);
      EnumDesktopWindows(desktop, delegate(IntPtr h, IntPtr l) {
        int p; GetWindowThreadProcessId(h, out p);
        if (set.Contains(p)) { PostMessageW(h, 0x10, IntPtr.Zero, IntPtr.Zero); n++; }
        return true;
      }, IntPtr.Zero);
      return n;
    }
    public static int CountWindowsOnDesktop(IntPtr desktop) {
      int n = 0;
      EnumDesktopWindows(desktop, delegate(IntPtr h, IntPtr l) { n++; return true; }, IntPtr.Zero);
      return n;
    }
  }

  // ---- Core Audio -------------------------------------------------------------------------------
  [ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  interface IMMDeviceEnumerator {
    [PreserveSig] int EnumAudioEndpoints(int dataFlow, int stateMask, out IMMDeviceCollection devices);
    [PreserveSig] int GetDefaultAudioEndpoint(int dataFlow, int role, out IMMDevice device);
  }
  [ComImport, Guid("0BD7A1BE-7A1A-44DB-8397-CC5392387B5E"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  interface IMMDeviceCollection {
    [PreserveSig] int GetCount(out int count);
    [PreserveSig] int Item(int index, out IMMDevice device);
  }
  [ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  interface IMMDevice {
    [PreserveSig] int Activate(ref Guid iid, int clsCtx, IntPtr activationParams, [MarshalAs(UnmanagedType.IUnknown)] out object iface);
  }
  // Read-only view: only the getters are used. The setters keep their place so the vtable lines up.
  [ComImport, Guid("5CDF2C82-841E-4546-9722-0CF74078229A"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  interface IAudioEndpointVolumeReadOnly {
    [PreserveSig] int RegisterControlChangeNotify(IntPtr notify);
    [PreserveSig] int UnregisterControlChangeNotify(IntPtr notify);
    [PreserveSig] int GetChannelCount(out uint count);
    [PreserveSig] int SetMasterVolumeLevel_UNUSED(float levelDB, ref Guid ctx);
    [PreserveSig] int SetMasterVolumeLevelScalar_UNUSED(float level, ref Guid ctx);
    [PreserveSig] int GetMasterVolumeLevel(out float levelDB);
    [PreserveSig] int GetMasterVolumeLevelScalar(out float level);
    [PreserveSig] int SetChannelVolumeLevel_UNUSED(uint channel, float levelDB, ref Guid ctx);
    [PreserveSig] int SetChannelVolumeLevelScalar_UNUSED(uint channel, float level, ref Guid ctx);
    [PreserveSig] int GetChannelVolumeLevel(uint channel, out float levelDB);
    [PreserveSig] int GetChannelVolumeLevelScalar(uint channel, out float level);
    [PreserveSig] int SetMute_UNUSED([MarshalAs(UnmanagedType.Bool)] bool mute, ref Guid ctx);
    [PreserveSig] int GetMute([MarshalAs(UnmanagedType.Bool)] out bool mute);
  }
  [ComImport, Guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  interface IAudioSessionManager2 {
    [PreserveSig] int GetAudioSessionControl(IntPtr guid, int flags, out IntPtr ctl);
    [PreserveSig] int GetSimpleAudioVolume(IntPtr guid, int flags, out IntPtr vol);
    [PreserveSig] int GetSessionEnumerator(out IAudioSessionEnumerator e);
  }
  [ComImport, Guid("E2F5BB11-0570-40CA-ACDD-3AA01277DEE8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  interface IAudioSessionEnumerator {
    [PreserveSig] int GetCount(out int count);
    [PreserveSig] int GetSession(int index, out IAudioSessionControl2 session);
  }
  [ComImport, Guid("BFB7FF88-7239-4FC9-8FA2-07C950BE9C6D"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  interface IAudioSessionControl2 {
    [PreserveSig] int GetState(out int state);
    [PreserveSig] int GetDisplayName([MarshalAs(UnmanagedType.LPWStr)] out string name);
    [PreserveSig] int SetDisplayName([MarshalAs(UnmanagedType.LPWStr)] string name, ref Guid ctx);
    [PreserveSig] int GetIconPath([MarshalAs(UnmanagedType.LPWStr)] out string path);
    [PreserveSig] int SetIconPath([MarshalAs(UnmanagedType.LPWStr)] string path, ref Guid ctx);
    [PreserveSig] int GetGroupingParam(out Guid g);
    [PreserveSig] int SetGroupingParam(ref Guid g, ref Guid ctx);
    [PreserveSig] int RegisterAudioSessionNotification(IntPtr n);
    [PreserveSig] int UnregisterAudioSessionNotification(IntPtr n);
    [PreserveSig] int GetSessionIdentifier([MarshalAs(UnmanagedType.LPWStr)] out string id);
    [PreserveSig] int GetSessionInstanceIdentifier([MarshalAs(UnmanagedType.LPWStr)] out string id);
    [PreserveSig] int GetProcessId(out uint pid);
    [PreserveSig] int IsSystemSoundsSession();
    [PreserveSig] int SetDuckingPreference([MarshalAs(UnmanagedType.Bool)] bool opt);
  }
  [ComImport, Guid("87CE5498-68D6-44E5-9215-6DA47EF883D8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  interface ISimpleAudioVolume {
    [PreserveSig] int SetMasterVolume(float level, ref Guid ctx);
    [PreserveSig] int GetMasterVolume(out float level);
    [PreserveSig] int SetMute([MarshalAs(UnmanagedType.Bool)] bool mute, ref Guid ctx);
    [PreserveSig] int GetMute([MarshalAs(UnmanagedType.Bool)] out bool mute);
  }
  [ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class MMDeviceEnumeratorCom { }

  public static class Endpoint {
    // Mute and master volume of the default render endpoint, READ ONLY. Returns "muted=<0|1> volume=<0..1>".
    public static string Read() {
      IMMDeviceEnumerator en = (IMMDeviceEnumerator)new MMDeviceEnumeratorCom();
      IMMDevice dev; int hr = en.GetDefaultAudioEndpoint(0, 0, out dev);
      if (hr != 0) return "unavailable(" + hr.ToString("X") + ")";
      Guid iid = typeof(IAudioEndpointVolumeReadOnly).GUID; object o;
      hr = dev.Activate(ref iid, 23, IntPtr.Zero, out o);
      if (hr != 0) return "unavailable(" + hr.ToString("X") + ")";
      IAudioEndpointVolumeReadOnly v = (IAudioEndpointVolumeReadOnly)o;
      bool m; float lvl; v.GetMute(out m); v.GetMasterVolumeLevelScalar(out lvl);
      return "muted=" + (m ? "1" : "0") + " volume=" + lvl.ToString("0.0000", System.Globalization.CultureInfo.InvariantCulture);
    }
  }

  // Mutes audio sessions of OUR process ids only, on every active render endpoint. Never the endpoint.
  public class AppMute {
    Dictionary<int, double> firstMuted = new Dictionary<int, double>();
    Dictionary<int, bool> seen = new Dictionary<int, bool>();
    public int Failures;
    public int Sessions;
    public double Epoch = Environment.TickCount;
    public bool Ready() {
      try { IMMDeviceEnumerator en = (IMMDeviceEnumerator)new MMDeviceEnumeratorCom(); IMMDeviceCollection c; return en.EnumAudioEndpoints(0, 1, out c) == 0; }
      catch (Exception) { return false; }
    }
    // One pass: returns how many of our sessions are muted (read back) after it.
    public int Pass(int[] pids) {
      HashSet<int> set = new HashSet<int>(pids); int muted = 0;
      try {
        IMMDeviceEnumerator en = (IMMDeviceEnumerator)new MMDeviceEnumeratorCom();
        IMMDeviceCollection col; if (en.EnumAudioEndpoints(0, 1, out col) != 0) return 0;
        int n; col.GetCount(out n);
        for (int i = 0; i < n; i++) {
          IMMDevice dev; if (col.Item(i, out dev) != 0) continue;
          Guid iid = typeof(IAudioSessionManager2).GUID; object o;
          if (dev.Activate(ref iid, 23, IntPtr.Zero, out o) != 0) continue;
          IAudioSessionEnumerator se; if (((IAudioSessionManager2)o).GetSessionEnumerator(out se) != 0) continue;
          int sc; se.GetCount(out sc);
          for (int s = 0; s < sc; s++) {
            IAudioSessionControl2 ctl; if (se.GetSession(s, out ctl) != 0) continue;
            uint pid; ctl.GetProcessId(out pid);
            if (!set.Contains((int)pid)) continue;
            ISimpleAudioVolume vol = (ISimpleAudioVolume)ctl; bool m; Guid ctx = Guid.Empty;
            if (vol.GetMute(out m) == 0 && !m) { vol.SetMute(true, ref ctx); vol.GetMute(out m); if (!m) Failures++; }
            seen[(int)pid] = true; Sessions++;
            if (m) { muted++; if (!firstMuted.ContainsKey((int)pid)) firstMuted[(int)pid] = Environment.TickCount - Epoch; }
          }
        }
      } catch (Exception) { Failures++; }
      return muted;
    }
    public string Summary() {
      StringBuilder sb = new StringBuilder();
      foreach (KeyValuePair<int, double> k in firstMuted) sb.Append("pid " + k.Key + " session muted (read back) " + k.Value.ToString("0") + " ms after launch; ");
      if (firstMuted.Count == 0) sb.Append("no audio session of ours appeared; ");
      sb.Append("set-mute failures=" + Failures);
      return sb.ToString();
    }
  }

  // ---- Watcher -----------------------------------------------------------------------------------
  // Samples every 200 ms what the owner could notice. Only process NAMES are ever recorded (never a window title,
  // typed text or anything else about what the owner is doing).
  //
  // What stops a run (VIOLATION, exit 97):
  //   - a process of ours is the foreground window's process
  //   - a visible window of ours exists on the owner's (input) desktop
  //   - a process of ours has a thread attached to any desktop other than the private one (checked per process,
  //     per thread, every second: the desktop name is READ from the system, not assumed)
  //   - the default audio endpoint's mute or volume changed (kept conservative: a test must never be the cause;
  //     the owner changing their own volume or mute also triggers this)
  //   - the cursor is hidden while any of the above holds
  //   - the cursor clip rectangle differs from the start (a process on a private desktop CAN change the clip
  //     rectangle of the input desktop - tested - so this stays a violation even when another process is
  //     foreground; the message names the foreground process and compares the rectangle with the work area and
  //     with the windows of ours)
  // What is only recorded ("owner activity (not a violation)"):
  //   - the cursor is hidden while every process of ours is on the private desktop and the foreground belongs to
  //     another process. A private-desktop process cannot hide the owner's cursor (tested), the Background build
  //     makes no ShowCursor call, and Windows itself hides the pointer while the owner types (SPI_GETMOUSEVANISH).
  public class Watcher {
    [StructLayout(LayoutKind.Sequential)] struct POINT { public int x, y; }
    [StructLayout(LayoutKind.Sequential)] struct RECT { public int l, t, r, b; }
    [StructLayout(LayoutKind.Sequential)] struct CURSORINFO { public int cbSize, flags; public IntPtr hCursor; public POINT pt; }
    delegate bool EnumProc(IntPtr hwnd, IntPtr lparam);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern int GetWindowThreadProcessId(IntPtr h, out int pid);
    [DllImport("user32.dll")] static extern bool GetCursorPos(out POINT p);
    [DllImport("user32.dll")] static extern bool GetClipCursor(out RECT r);
    [DllImport("user32.dll")] static extern bool GetCursorInfo(ref CURSORINFO ci);
    [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc proc, IntPtr l);
    [DllImport("user32.dll")] static extern bool EnumDesktopWindows(IntPtr desktop, EnumProc proc, IntPtr lparam);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] static extern bool ClientToScreen(IntPtr h, ref POINT p);
    [DllImport("user32.dll")] static extern bool SystemParametersInfo(int action, int param, out RECT r, int winini);
    [DllImport("user32.dll")] static extern int GetSystemMetrics(int i);

    class ProcInfo { public string Name; public string Desktops = ""; public long Next; public int Checks; public int FirstSeenMs; public string Reported = ""; public int Unknown; public bool UnknownReported; }

    public IntPtr Job, Desk; public string DeskName = "";
    public StringBuilder Log = new StringBuilder(); public List<string> Violations = new List<string>();
    public int Samples; public int FgChanges; public int CursorMoves; public int OursFgSamples;
    public int OwnerHideEpisodes, OwnerHideSamples, ClipEpisodes, ClipSamples, DisplayChanges;
    public string BaselineFg, BaselineCursor, BaselineClip, BaselineScreen, BaselineEndpoint; public bool BaselineHidden;
    Thread th; volatile bool stop; string lastFg = ""; string lastEndpoint = ""; string reportedEndpoint = ""; POINT lastCursor;
    object gate = new object();
    System.Diagnostics.Stopwatch clock = System.Diagnostics.Stopwatch.StartNew();
    long lastMoveMs = -1;
    Dictionary<int, ProcInfo> procs = new Dictionary<int, ProcInfo>();
    string fgName = "none"; int fgPidCached = -1;
    bool hideActive, hideAttributed; long hideStart; int hideSamples;
    bool clipActive; string clipLast = ""; long clipStart; int clipSamples;
    bool fgOursActive, windowsActive;

    string FgNow(out int pid) {
      IntPtr h = GetForegroundWindow(); pid = 0;
      if (h != IntPtr.Zero) GetWindowThreadProcessId(h, out pid);
      if (pid != fgPidCached) { fgPidCached = pid; fgName = Native.ProcName(pid); }
      return "process=" + fgName + " pid=" + pid;
    }
    static string ClipText() { RECT r; GetClipCursor(out r); return r.l + "," + r.t + "," + r.r + "," + r.b; }
    // The whole virtual screen, in the same form as ClipText. With no clip set, GetClipCursor returns exactly this.
    static string ScreenText() { int vx = GetSystemMetrics(76), vy = GetSystemMetrics(77), vw = GetSystemMetrics(78), vh = GetSystemMetrics(79); return vx + "," + vy + "," + (vx + vw) + "," + (vy + vh); }
    static bool CursorShowing() { CURSORINFO ci = new CURSORINFO(); ci.cbSize = Marshal.SizeOf(typeof(CURSORINFO)); GetCursorInfo(ref ci); return (ci.flags & 1) != 0; }
    static string EndpointText() { try { return Endpoint.Read(); } catch (Exception e) { return "error " + e.GetType().Name; } }

    public void Baseline() {
      int pid; BaselineFg = FgNow(out pid); lastFg = BaselineFg;
      POINT p; GetCursorPos(out p); lastCursor = p; BaselineCursor = p.x + "," + p.y;
      BaselineClip = ClipText(); BaselineScreen = ScreenText(); BaselineHidden = !CursorShowing(); BaselineEndpoint = EndpointText(); lastEndpoint = BaselineEndpoint; reportedEndpoint = BaselineEndpoint;
    }
    public void Start(IntPtr job) { Start(job, IntPtr.Zero, ""); }
    // desk / deskName: the private desktop of this run. Every process of ours must stay attached to deskName.
    public void Start(IntPtr job, IntPtr desk, string deskName) {
      Job = job; Desk = desk; DeskName = deskName ?? ""; stop = false; LastSampleOkMs = clock.ElapsedMilliseconds;
      th = new Thread(Loop); th.IsBackground = true; th.SetApartmentState(ApartmentState.MTA); th.Start();
    }
    public void Stop() { stop = true; if (th != null) th.Join(3000); }

    string Stamp() { return DateTime.Now.ToString("HH:mm:ss.fff"); }
    void Note(string s) { lock (gate) { Log.AppendLine(Stamp() + " " + s); } }
    void Violation(string s) { lock (gate) { Violations.Add(s); Log.AppendLine(Stamp() + " VIOLATION " + s); } }

    // Fail closed: a watcher that cannot sample is blind, so 5 failed samples in a row (about 1 s) stop the run.
    int sampleErrors; bool blindReported;
    public long LastSampleOkMs = 0;
    public long NowMs() { return clock.ElapsedMilliseconds; }
    void Loop() {
      while (!stop) {
        try { Sample(); sampleErrors = 0; LastSampleOkMs = clock.ElapsedMilliseconds; }
        catch (Exception e) {
          sampleErrors++; Note("watcher sample error " + e.GetType().Name);
          if (sampleErrors >= 5 && !blindReported) { blindReported = true; Violation("the watcher failed " + sampleErrors + " samples in a row (" + e.GetType().Name + "); it cannot see the owner's desktop, so the run is stopped"); }
        }
        Thread.Sleep(200);
      }
      try { Sample(); } catch (Exception) { }
    }

    // Describes how the rectangle relates to things that could have made it. Evidence for the reader only.
    string ClipEvidence(string clip) {
      string[] a = clip.Split(','); int l = int.Parse(a[0]), t = int.Parse(a[1]), r = int.Parse(a[2]), b = int.Parse(a[3]);
      List<string> ev = new List<string>();
      RECT wa; if (SystemParametersInfo(0x30 /*SPI_GETWORKAREA*/, 0, out wa, 0) && wa.l == l && wa.t == t && wa.r == r && wa.b == b) ev.Add("equals the monitor work area");
      int vx = GetSystemMetrics(76), vy = GetSystemMetrics(77), vw = GetSystemMetrics(78), vh = GetSystemMetrics(79);
      if (vx == l && vy == t && vx + vw == r && vy + vh == b) ev.Add("equals the whole screen");
      int match = 0, wins = 0;
      if (Desk != IntPtr.Zero) {
        EnumDesktopWindows(Desk, delegate(IntPtr h, IntPtr lp) {
          wins++; RECT wr; RECT cr; POINT tl; POINT br;
          if (GetWindowRect(h, out wr) && wr.l == l && wr.t == t && wr.r == r && wr.b == b) match++;
          else if (GetClientRect(h, out cr)) { tl.x = cr.l; tl.y = cr.t; br.x = cr.r; br.y = cr.b; ClientToScreen(h, ref tl); ClientToScreen(h, ref br); if (tl.x == l && tl.y == t && br.x == r && br.y == b) match++; }
          return true; }, IntPtr.Zero);
        ev.Add(match > 0 ? ("matches the rectangle of " + match + " window(s) of ours on the private desktop") : ("matches none of the " + wins + " window(s) of ours on the private desktop"));
      }
      if (ev.Count == 0) return "is a custom rectangle";
      return string.Join(", ", ev.ToArray());
    }

    void Sample() {
      Samples++; long now = clock.ElapsedMilliseconds;
      int[] jp = Native.JobPids(Job); HashSet<int> ours = new HashSet<int>(jp);

      // 1. per process of ours: which desktop each thread is attached to, read now (every 200 ms at first, then every second)
      bool onInput = false; string onInputWhy = "";
      foreach (int p0 in jp) {
        ProcInfo pi; if (!procs.TryGetValue(p0, out pi)) { pi = new ProcInfo(); pi.Name = Native.ProcName(p0); pi.FirstSeenMs = (int)now; lock (gate) { procs[p0] = pi; } }
        if (DeskName.Length > 0 && now >= pi.Next) {
          string d = Native.ProcessDesktops(p0); pi.Checks++; pi.Next = now + (pi.Checks < 5 ? 200 : 1000);
          if (d != pi.Desktops) { pi.Desktops = d; Note("process pid " + p0 + " (" + pi.Name + ") is attached to desktop " + d); }
          if (d == "unknown") pi.Unknown++; else pi.Unknown = 0;
          // Fail closed: a live process of ours whose desktop cannot be read for 10 checks in a row is not verified.
          if (pi.Unknown >= 10 && !pi.UnknownReported) {
            bool alive = false; try { alive = !System.Diagnostics.Process.GetProcessById(p0).HasExited; } catch (Exception) { }
            if (alive) { pi.UnknownReported = true; Violation("the desktop of process pid " + p0 + " (" + pi.Name + ") could not be read in " + pi.Unknown + " checks in a row; its isolation is not verified"); }
          }
        }
        if (DeskName.Length > 0 && pi.Desktops.Length > 0 && pi.Desktops != "unknown") {
          foreach (string dn in pi.Desktops.Split('|')) if (dn != DeskName) {
            onInput = true; onInputWhy = "attached to another desktop (pid " + p0 + ", " + pi.Name + ", desktop " + dn + ")";
            if (pi.Reported != pi.Desktops) { pi.Reported = pi.Desktops; Violation("a process of ours is not on the private desktop: " + onInputWhy + " (private desktop is " + DeskName + ")"); }
          }
        }
      }

      // 2. foreground
      int pid; string fg = FgNow(out pid);
      if (fg != lastFg) { FgChanges++; Note("foreground now " + fg + (ours.Contains(pid) ? "  <-- OURS" : "  (not ours)")); lastFg = fg; }
      bool fgOurs = pid != 0 && ours.Contains(pid);
      if (fgOurs) { OursFgSamples++; if (!fgOursActive) Violation("a window of our processes is the foreground window: " + fg); }
      fgOursActive = fgOurs;

      // 3. any visible top-level window of ours on the owner's desktop (they should all be on the private one)
      int found = 0;
      EnumWindows(delegate(IntPtr h, IntPtr l) { int wp; GetWindowThreadProcessId(h, out wp); if (ours.Contains(wp) && IsWindowVisible(h)) found++; return true; }, IntPtr.Zero);
      if (found > 0 && !windowsActive) Violation("a visible window of our processes is on the owner's desktop (" + found + ")");
      windowsActive = found > 0;

      string why = fgOurs ? "the foreground process" : (found > 0 ? "showing a window on the owner's desktop" : (onInput ? onInputWhy : ""));
      bool attributed = why.Length > 0;

      // 4. pointer
      POINT p; GetCursorPos(out p);
      if (p.x != lastCursor.x || p.y != lastCursor.y) { CursorMoves++; lastCursor = p; lastMoveMs = now; }
      bool hidden = !CursorShowing();
      if (!BaselineHidden && hidden) {
        if (!hideActive) {
          hideActive = true; hideStart = now; hideSamples = 0; hideAttributed = false;
          string since = lastMoveMs < 0 ? "no pointer move seen yet" : ("last pointer move " + (now - lastMoveMs) + " ms ago");
          if (attributed) { hideAttributed = true; Violation("the cursor is hidden while a process of ours is " + why + " (foreground " + fg + ")"); }
          else { OwnerHideEpisodes++; Note("owner activity (not a violation): the cursor is hidden; foreground " + fg + "; " + jp.Length + " process(es) of ours alive, all on the private desktop; " + since); }
        } else if (attributed && !hideAttributed) { hideAttributed = true; Violation("the cursor is hidden while a process of ours is " + why + " (foreground " + fg + ")"); }
        hideSamples++;
        if (!hideAttributed) OwnerHideSamples++;
      } else if (hideActive) {
        hideActive = false;
        Note("cursor visible again after " + (now - hideStart) + " ms (" + hideSamples + " samples)" + (hideAttributed ? "" : "  [owner activity]"));
      }

      string clip = ClipText();
      if (clip != BaselineClip) {
        clipSamples++;
        if (!clipActive || clip != clipLast) {
          clipActive = true; clipLast = clip; clipStart = now; ClipEpisodes++;
          // A changed screen size shows up here too: tell it apart for the reader (2026-12-10, after a monitor switch stopped six lanes).
          bool displayChange = BaselineClip == BaselineScreen && clip == ScreenText() && clip != BaselineScreen;
          if (displayChange) DisplayChanges++;
          Violation("cursor clip rectangle is " + clip + ", was " + BaselineClip + "; foreground " + fg + "; "
            + (attributed ? ("a process of ours is " + why) : (jp.Length + " process(es) of ours alive, all on the private desktop")) + "; rectangle " + ClipEvidence(clip)
            + (displayChange
              ? ". DISPLAY CHANGE, NOT A CURSOR CLIP: the rectangle was the whole screen when the run started (" + BaselineScreen + ") and is the whole screen now, so the screen itself changed size: a monitor was switched, connected or removed, or the resolution was changed. Nothing in the engine or the harness changes the display mode, and a clip set by a process would be smaller than the screen. This run is void and stops, but it is the owner's own hardware or settings (rule 6 of _rules.md): write the record's name and this reading into your progress file, wait a few minutes and run again"
              : ". A process on a private desktop CAN change this rectangle, so it stays a violation; the owner's own applications also set it (a drag or a maximised window)"));
        }
      } else if (clipActive) { clipActive = false; Note("cursor clip back to " + BaselineClip + " after " + (now - clipStart) + " ms"); }

      // 5. audio endpoint (read only)
      string ep = EndpointText();
      if (ep != BaselineEndpoint && ep != reportedEndpoint) { reportedEndpoint = ep; Violation("endpoint audio state is " + ep + ", was " + BaselineEndpoint + " (a test must never change it; if you changed your own volume or mute at this moment, that triggers this too)"); }
      lastEndpoint = ep;
    }
    public string Report() {
      StringBuilder sb = new StringBuilder();
      sb.AppendLine("baseline foreground : " + BaselineFg);
      sb.AppendLine("baseline cursor     : " + BaselineCursor + "  clip " + BaselineClip + "  hidden=" + BaselineHidden);
      sb.AppendLine("baseline endpoint   : " + BaselineEndpoint);
      sb.AppendLine("private desktop     : " + (DeskName.Length > 0 ? DeskName : "(none: watch-only)"));
      lock (gate) {
        foreach (KeyValuePair<int, ProcInfo> k in procs)
          sb.AppendLine("process of ours     : pid " + k.Key + " (" + k.Value.Name + ") desktop " + (k.Value.Desktops.Length > 0 ? k.Value.Desktops : "(not checked)") + ", verified " + k.Value.Checks + " time(s), first seen " + k.Value.FirstSeenMs + " ms after the watcher started");
      }
      sb.AppendLine("samples=" + Samples + " (every 200 ms)  foreground changes=" + FgChanges + "  cursor moves (owner)=" + CursorMoves + "  our-foreground samples=" + OursFgSamples);
      sb.AppendLine("owner activity (not violations): cursor-hidden episodes=" + OwnerHideEpisodes + " (" + OwnerHideSamples + " samples)");
      sb.AppendLine("clip-rectangle changes (violations): episodes=" + ClipEpisodes + " (" + clipSamples + " samples)" + (DisplayChanges > 0 ? "  of which display changes (the screen changed size; owner hardware or settings, run again later): " + DisplayChanges : ""));
      sb.AppendLine("baseline screen     : " + BaselineScreen);
      sb.AppendLine("last foreground     : " + lastFg);
      sb.AppendLine("last endpoint       : " + lastEndpoint);
      sb.AppendLine("violations          : " + Violations.Count);
      lock (gate) { sb.Append(Log.ToString()); }
      return sb.ToString();
    }
  }
}
'@
}

function Get-DesktopName { [SunIso.Native]::CurrentDesktopName() }

# The inner scripts call this first: a game test may only run on a private desktop made by run_isolated.ps1.
function Assert-IsolatedDesktop {
    $name = Get-DesktopName
    if ($name -notlike 'SunIso_*' -or -not $env:SUN_ISO_TOKEN) {
        throw "Refusing to run: this script starts the game and may only run through modernization\bench\run_isolated.ps1 (current desktop '$name'). Nothing was started."
    }
}

# Read-only endpoint state; there is deliberately no way to set it from here.
function Get-EndpointState { [SunIso.Endpoint]::Read() }

# True when the exe carries the engine's [Benchmark] Background key (its BackgroundWaitSec string is a literal in the exe).
function Test-ExeHasBackgroundKey([string]$Path) { [SunIso.Native]::FileContains($Path, 'BackgroundWaitSec') }

# ---------------------------------------------------------------------------------------------------------
# Tests never reach the owner's Discord (or any other per-user integration). Added 2026-11-28 after a smoke run
# connected to the owner's real Discord. A private desktop does NOT isolate named pipes (discord-ipc-N), so the only
# defence is that the game never tries: the game's SUN.INI has the Discord keys forced off before launch, and the
# harness then checks the owner's registry and the run's debug logs. Nothing here opens, enumerates or talks to
# Discord or its pipes; the registry is read by NAME only.
#
#   Set-DiscordOffInIni <ini>   inner scripts call it on EVERY SUN.INI the game will read, right before launching
#                               (after any -IniSet edits). It forces [CnCNet] DiscordStatus=0, DiscordInvites=0 and
#                               WritePathToRegistry=0 (engine: code/shellcncnet.cpp reads them from section [CnCNet];
#                               code/discordrpc.cpp opens the pipe and Register_Launch writes
#                               HKCU\Software\Classes\discord-<app id> only when status and invites are on;
#                               CnCNet_Write_Install_Path writes HKCU\SOFTWARE\TiberianSun\InstallPath). It refuses the
#                               install's SUN.INI, verifies by read-back, and records the result for run_isolated.ps1.
#   The rest are used by run_isolated.ps1: registry before/after comparison, run guard, debug log scan.
# ---------------------------------------------------------------------------------------------------------
$script:DiscordForceKeys = @('DiscordStatus', 'DiscordInvites', 'WritePathToRegistry')
# Processes of a run that are helpers, not the game. Anything else in the job is treated as the game.
$script:DiscordHelperProcs = @('powershell', 'pwsh', 'conhost', 'openconsole', 'cmd', 'py', 'python', 'pythonw', 'nvidia-smi', 'timeout', 'werfault', 'csc', 'cvtres', 'vbcscompiler')

function Add-DiscordRecordLine([string]$Line) {
    if ($env:SUN_ISO_DISCORD_RECORD) {
        try { Add-Content -LiteralPath $env:SUN_ISO_DISCORD_RECORD -Value $Line -Encoding ASCII } catch { }
    }
}

# Returns @{ Key -> list of values } for the forced keys found in [CnCNet] sections of these lines.
function Get-DiscordForcedKeyValues([string[]]$Lines) {
    $found = @{}
    foreach ($k in $script:DiscordForceKeys) { $found[$k] = New-Object System.Collections.ArrayList }
    $inSec = $false
    foreach ($l in $Lines) {
        if ($l -match '^\s*\[([^\]]*)\]') { $inSec = ($Matches[1].Trim() -ieq 'CnCNet'); continue }
        if ($inSec -and $l -match '^\s*(\w+)\s*=\s*(.*?)\s*$') {
            $name = $Matches[1]; $val = $Matches[2]
            foreach ($k in $script:DiscordForceKeys) { if ($name -ieq $k) { $null = $found[$k].Add($val) } }
        }
    }
    return $found
}

# Pure text transform (no file access): the lines with the forced keys set exactly once, in [CnCNet].
function ConvertTo-DiscordOffLines([string[]]$Lines) {
    $out = New-Object System.Collections.Generic.List[string]
    $inSec = $false; $done = $false
    foreach ($l in $Lines) {
        if ($l -match '^\s*\[([^\]]*)\]') {
            $inSec = ($Matches[1].Trim() -ieq 'CnCNet')
            $out.Add($l)
            if ($inSec -and -not $done) { $done = $true; foreach ($k in $script:DiscordForceKeys) { $out.Add("$k=0") } }
            continue
        }
        if ($inSec -and $l -match '^\s*(\w+)\s*=') {
            $name = $Matches[1]; $drop = $false
            foreach ($k in $script:DiscordForceKeys) { if ($name -ieq $k) { $drop = $true } }
            if ($drop) { continue }
        }
        $out.Add($l)
    }
    if (-not $done) {
        if ($out.Count -gt 0 -and $out[$out.Count - 1].Trim() -ne '') { $out.Add('') }
        $out.Add('[CnCNet]'); foreach ($k in $script:DiscordForceKeys) { $out.Add("$k=0") }
    }
    return , @($out.ToArray())
}

function Set-DiscordOffInIni {
    param([Parameter(Mandatory = $true)][string]$IniPath, [string]$InstallDir = '')
    if (-not $InstallDir) { $InstallDir = $SunGame }
    $full = [System.IO.Path]::GetFullPath($IniPath)
    $dir = (Split-Path -Parent $full).TrimEnd('\')
    if ($dir -ieq ([System.IO.Path]::GetFullPath($InstallDir)).TrimEnd('\')) { throw "Set-DiscordOffInIni refuses the install's SUN.INI ($full): a test never writes into the install." }
    if (-not (Test-Path -LiteralPath $full)) { throw "Set-DiscordOffInIni: $full does not exist; the game would run with the default settings (Discord on)." }
    $latin1 = [System.Text.Encoding]::GetEncoding(28591)   # byte-preserving round trip
    $text = $latin1.GetString([System.IO.File]::ReadAllBytes($full))
    $eol = if ($text.Contains("`r`n") -or -not $text.Contains("`n")) { "`r`n" } else { "`n" }
    $lines = [regex]::Split($text, '\r\n|\n|\r')
    if ($lines.Count -gt 0 -and $lines[$lines.Count - 1] -eq '') { $lines = @($lines | Select-Object -First ($lines.Count - 1)) }
    $new = ConvertTo-DiscordOffLines $lines
    $tmp = "$full.discordtmp"
    [System.IO.File]::WriteAllBytes($tmp, $latin1.GetBytes((($new -join $eol) + $eol)))
    Move-Item -LiteralPath $tmp -Destination $full -Force
    # read-back from disk
    $back = [regex]::Split($latin1.GetString([System.IO.File]::ReadAllBytes($full)), '\r\n|\n|\r')
    $vals = Get-DiscordForcedKeyValues $back
    foreach ($k in $script:DiscordForceKeys) {
        if ($vals[$k].Count -ne 1 -or $vals[$k][0] -ne '0') { throw "Set-DiscordOffInIni: read-back of $full failed for ${k}: [" + ($vals[$k] -join ',') + "]. Nothing may be launched from this INI." }
    }
    $summary = ($script:DiscordForceKeys | ForEach-Object { "$_=0" }) -join ','
    Add-DiscordRecordLine ("forced-off ini=$full dir=$dir keys=$summary readback=ok at=" + (Get-Date -Format 'HH:mm:ss'))
    Write-Host "Discord forced off in $full ($summary, read back ok)"
}

# ---- the owner's registry: NAMES of HKCU\Software\Classes\discord-* subkeys (never values of existing keys) ----
# Returns the sorted names, or $null if the registry could not be read.
function Get-DiscordClassKeyNames {
    $k = $null
    try {
        $k = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey('Software\Classes', $false)
        if ($null -eq $k) { return $null }
        return , @($k.GetSubKeyNames() | Where-Object { $_ -like 'discord-*' } | Sort-Object)
    } catch { return $null } finally { if ($k) { $k.Dispose() } }
}

# Pure: the names in After that are not in Before.
function Get-NewNames([string[]]$Before, [string[]]$After) {
    $set = @{}; foreach ($b in @($Before)) { $set[$b.ToLowerInvariant()] = $true }
    return , @(@($After) | Where-Object { $_ -and -not $set.ContainsKey($_.ToLowerInvariant()) })
}

# The launch command of a key that THIS RUN created (only ever called for a name that is new since the baseline).
function Get-DiscordClassKeyCommand([string]$Name) {
    if ($Name -notmatch '^discord-[A-Za-z0-9_.\-]+$') { return '' }
    $k = $null
    try { $k = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey("Software\Classes\$Name\shell\open\command", $false); if ($k) { return [string]$k.GetValue('') } } catch { } finally { if ($k) { $k.Dispose() } }
    return ''
}

function Remove-DiscordClassKey([string]$Name) {
    if ($Name -notmatch '^discord-[A-Za-z0-9_.\-]+$') { return $false }
    $p = $null
    try { $p = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey('Software\Classes', $true); $p.DeleteSubKeyTree($Name, $false); return $true } catch { return $false } finally { if ($p) { $p.Dispose() } }
}

# HKCU\SOFTWARE\TiberianSun InstallPath (written by CnCNet_Write_Install_Path when WritePathToRegistry is on).
function Get-TsInstallPathState {
    $k = $null
    try {
        $k = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey('SOFTWARE\TiberianSun', $false)
        if ($null -eq $k) { return [pscustomobject]@{ KeyExists = $false; Value = $null; Readable = $true } }
        $v = $k.GetValue('InstallPath', $null)
        return [pscustomobject]@{ KeyExists = $true; Value = $(if ($null -eq $v) { $null } else { [string]$v }); Readable = $true }
    } catch { return [pscustomobject]@{ KeyExists = $false; Value = $null; Readable = $false } } finally { if ($k) { $k.Dispose() } }
}
function Restore-TsInstallPath($Baseline) {
    $k = $null
    try {
        if ($Baseline.KeyExists) {
            $k = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey('SOFTWARE\TiberianSun', $true)
            if ($null -eq $Baseline.Value) { $k.DeleteValue('InstallPath', $false) } else { $k.SetValue('InstallPath', $Baseline.Value, [Microsoft.Win32.RegistryValueKind]::String) }
        } else {
            $k = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey('SOFTWARE\TiberianSun', $true)
            if ($k) {
                if ($k.SubKeyCount -eq 0 -and @($k.GetValueNames()).Count -le 1) { $k.Dispose(); $k = $null; [Microsoft.Win32.Registry]::CurrentUser.DeleteSubKey('SOFTWARE\TiberianSun', $false) }
            }
        }
        return $true
    } catch { return $false } finally { if ($k) { $k.Dispose() } }
}

# True if a command / path text points into one of the folders this run used.
function Test-PathInDirs([string]$Text, [string[]]$Dirs) {
    if (-not $Text) { return $false }
    foreach ($d in @($Dirs)) { if ($d -and $Text.IndexOf($d.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase) -ge 0) { return $true } }
    return $false
}

# What the harness learned from the record the inner scripts wrote: the INIs forced off and the folders they sit in.
function Get-DiscordRecordInfo([string]$Path) {
    $info = [pscustomobject]@{ Exists = $false; Forced = 0; Dirs = @(); Lines = @() }
    if (-not $Path -or -not (Test-Path -LiteralPath $Path)) { return $info }
    $lines = @(Get-Content -LiteralPath $Path -ErrorAction SilentlyContinue)
    $info.Exists = $true; $info.Lines = $lines
    $dirs = New-Object System.Collections.ArrayList
    foreach ($l in $lines) {
        if ($l -match '^forced-off ini=.* dir=(.+?) keys=.* readback=ok') { $info.Forced++; $null = $dirs.Add($Matches[1]) }
    }
    $info.Dirs = @($dirs | Select-Object -Unique)
    return $info
}

# Live guard (called every 0.5 s by run_isolated.ps1). Returns a violation text, or $null.
#   - a game process (anything in the job that is not a known helper) while no INI has been forced off
#   - a discord-* class key that did not exist at the baseline
function Get-DiscordLiveViolation($JobPidList, [string]$RecordPath, [string[]]$BaselineKeys) {
    $rec = Get-DiscordRecordInfo $RecordPath
    if ($rec.Forced -eq 0) {
        foreach ($p in @($JobPidList)) {
            $n = [SunIso.Native]::ProcName([int]$p)
            if ($n -match '^pid\d+$' -or $n -eq 'none') { continue }
            if ($script:DiscordHelperProcs -notcontains $n.ToLowerInvariant()) {
                return "a game process ($n, pid $p) is running but no SUN.INI was forced Discord-off first (the inner script must call Set-DiscordOffInIni from isolation.ps1 before launching); stopping before it can reach the owner's Discord"
            }
        }
    }
    $now = Get-DiscordClassKeyNames
    if ($null -ne $now) {
        $new = Get-NewNames $BaselineKeys $now
        if ($new.Count -gt 0) { return "a new HKCU\Software\Classes key appeared during the run: " + ($new -join ', ') + " (names only)" }
    }
    return $null
}

# After the run: scan the run's debug logs (and result copies) for Discord activity. Returns the hit lines
# ("file: matching text"), the number of files scanned in $script:DiscordScanned.
function Find-DiscordLogHits([string[]]$Dirs, [datetime]$Since, [string]$ResultsDir, [string]$Label) {
    $hits = New-Object System.Collections.ArrayList; $scanned = 0
    $files = New-Object System.Collections.ArrayList
    foreach ($d in @($Dirs)) {
        if ($d -and (Test-Path -LiteralPath $d)) {
            Get-ChildItem -LiteralPath $d -Recurse -File -Filter 'DEBUG_*.LOG' -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $Since.AddSeconds(-5) } | ForEach-Object { $null = $files.Add($_.FullName) }
        }
    }
    if ($ResultsDir -and $Label -and (Test-Path -LiteralPath $ResultsDir)) {
        Get-ChildItem -LiteralPath $ResultsDir -File -Filter "$Label*.log" -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $Since.AddSeconds(-5) } | ForEach-Object { $null = $files.Add($_.FullName) }
    }
    foreach ($f in ($files | Select-Object -Unique)) {
        try {
            $fs = [System.IO.File]::Open($f, 'Open', 'Read', 'ReadWrite')
            try { $sr = New-Object System.IO.StreamReader($fs, [System.Text.Encoding]::GetEncoding(28591)); $t = $sr.ReadToEnd() } finally { $fs.Dispose() }
            $scanned++
            foreach ($m in [regex]::Matches($t, 'Discord: (pipe \d+ opened|handshake sent|subscribed to join events|status sent|status cleared|launch command registered)')) {
                $null = $hits.Add((Split-Path -Leaf $f) + ': ' + $m.Value)
            }
        } catch { }
    }
    $script:DiscordScanned = $scanned
    return , @($hits | Select-Object -Unique)
}
