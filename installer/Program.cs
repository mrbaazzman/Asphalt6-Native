using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
using System.Text;
using System.Threading;
using System.Windows.Forms;

[assembly: AssemblyTitle("Asphalt 6: Adrenaline HD Setup")]
[assembly: AssemblyDescription("Clean PC setup utility for Asphalt 6: Adrenaline HD Native")]
[assembly: AssemblyCompany("Asphalt 6 Native")]
[assembly: AssemblyProduct("Asphalt 6: Adrenaline HD Native")]
[assembly: AssemblyCopyright("Apache-2.0 Open Source Runtime")]
[assembly: AssemblyVersion("1.0.0.0")]
[assembly: AssemblyFileVersion("1.0.0.0")]

namespace Asphalt6Installer
{
    [ComImport]
    [Guid("00021401-0000-0000-C000-000000000046")]
    internal class ShellLink
    {
    }

    [ComImport]
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    [Guid("000214F9-0000-0000-C000-000000000046")]
    internal interface IShellLinkW
    {
        void GetPath([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder pszFile, int cchMaxPath, IntPtr pfd, int fFlags);
        void GetIDList(out IntPtr ppidl);
        void SetIDList(IntPtr pidl);
        void GetDescription([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder pszName, int cchMaxName);
        void SetDescription([MarshalAs(UnmanagedType.LPWStr)] string pszName);
        void GetWorkingDirectory([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder pszDir, int cchMaxPath);
        void SetWorkingDirectory([MarshalAs(UnmanagedType.LPWStr)] string pszDir);
        void GetArguments([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder pszArgs, int cchMaxPath);
        void SetArguments([MarshalAs(UnmanagedType.LPWStr)] string pszArgs);
        void GetHotkey(out short pwHotkey);
        void SetHotkey(short wHotkey);
        void GetShowCmd(out int piShowCmd);
        void SetShowCmd(int iShowCmd);
        void GetIconLocation([Out, MarshalAs(UnmanagedType.LPWStr)] StringBuilder pszIconPath, int cchIconPath, out int piIcon);
        void SetIconLocation([MarshalAs(UnmanagedType.LPWStr)] string pszIconPath, int iIcon);
        void SetRelativePath([MarshalAs(UnmanagedType.LPWStr)] string pszPathRel, int dwReserved);
        void Resolve(IntPtr hwnd, int fFlags);
        void SetPath([MarshalAs(UnmanagedType.LPWStr)] string pszFile);
    }

    internal sealed class InstallJob
    {
        public string ApkPath;
        public string GamedataDir;
        public string DestDir;
        public bool CreateDesktopShortcut;
    }

    internal sealed class NativeMemoryStream : Stream
    {
        private readonly IntPtr ptr;
        private readonly long length;
        private long pos;

        public NativeMemoryStream(IntPtr ptr, long length)
        {
            this.ptr = ptr;
            this.length = length;
            this.pos = 0;
        }

        public override bool CanRead { get { return true; } }
        public override bool CanSeek { get { return true; } }
        public override bool CanWrite { get { return false; } }
        public override long Length { get { return length; } }
        public override long Position
        {
            get { return pos; }
            set { Seek(value, SeekOrigin.Begin); }
        }

        public override void Flush() { }
        public override void SetLength(long value) { throw new NotSupportedException(); }
        public override void Write(byte[] buffer, int offset, int count) { throw new NotSupportedException(); }

        public override long Seek(long offset, SeekOrigin origin)
        {
            long next;
            if (origin == SeekOrigin.Begin) next = offset;
            else if (origin == SeekOrigin.Current) next = pos + offset;
            else next = length + offset;
            if (next < 0 || next > length)
                throw new ArgumentOutOfRangeException("offset");
            pos = next;
            return pos;
        }

        public override int Read(byte[] buffer, int offset, int count)
        {
            if (pos >= length || count <= 0) return 0;
            long avail = length - pos;
            int n = count < avail ? count : (int)avail;
            Marshal.Copy(new IntPtr(ptr.ToInt64() + pos), buffer, offset, n);
            pos += n;
            return n;
        }
    }

    internal static class InstallerEngine
    {
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
        private static extern IntPtr FindResourceW(IntPtr hModule, IntPtr lpName, IntPtr lpType);

        [DllImport("kernel32.dll")]
        private static extern IntPtr LoadResource(IntPtr hModule, IntPtr hResInfo);

        [DllImport("kernel32.dll")]
        private static extern IntPtr LockResource(IntPtr hResData);

        [DllImport("kernel32.dll")]
        private static extern uint SizeofResource(IntPtr hModule, IntPtr hResInfo);

        private const string PayloadPrefix = "Asphalt6.Payload.";
        private const string PayloadZipResource = "Asphalt6.Payload.zip";

        private static Stream OpenRsrcArchiveStream()
        {
            IntPtr hMod = Marshal.GetHINSTANCE(typeof(Program).Module);
            if (hMod == IntPtr.Zero) return null;
            IntPtr hInfo = FindResourceW(hMod, new IntPtr(101), new IntPtr(10));
            if (hInfo == IntPtr.Zero) return null;
            uint sz = SizeofResource(hMod, hInfo);
            if (sz == 0) return null;
            IntPtr hData = LoadResource(hMod, hInfo);
            if (hData == IntPtr.Zero) return null;
            IntPtr p = LockResource(hData);
            if (p == IntPtr.Zero) return null;
            return new NativeMemoryStream(p, sz);
        }

        public static bool HasEmbeddedArchive(Assembly asm)
        {
            return asm.GetManifestResourceInfo(PayloadZipResource) != null;
        }

        public static bool HasEmbeddedPayload(Assembly asm)
        {
            string[] items = { "Asphalt6.exe", "guest.bin", "libEGL.dll", "libGLESv2.dll", "d3dcompiler_47.dll" };
            foreach (string item in items)
            {
                if (asm.GetManifestResourceInfo(PayloadPrefix + item) == null)
                    return false;
            }
            return true;
        }

        public static string NormalizeInstallPath(string raw)
        {
            if (string.IsNullOrEmpty(raw))
                return string.Empty;

            string s = raw.Trim().Replace('/', '\\');
            while (s.Contains("\\\\"))
                s = s.Replace("\\\\", "\\");
            s = s.TrimEnd('\\');
            if (s.Length == 0)
                return string.Empty;

            string tail = Path.GetFileName(s);
            if (string.Equals(tail, "Asphalt6", StringComparison.OrdinalIgnoreCase))
                return s;

            return s + "\\Asphalt6";
        }

        public static string ResolveGamedataDir(string raw)
        {
            if (string.IsNullOrWhiteSpace(raw))
                return null;
            string s = Path.GetFullPath(raw.Trim().Trim('"'));
            if (!Directory.Exists(s))
                return null;
            if (File.Exists(Path.Combine(s, "file00a.bin")) &&
                File.Exists(Path.Combine(s, "soundinfo.bin")))
            {
                return s;
            }
            string nested = Path.Combine(s, "gamedata");
            if (Directory.Exists(nested) &&
                File.Exists(Path.Combine(nested, "file00a.bin")) &&
                File.Exists(Path.Combine(nested, "soundinfo.bin")))
            {
                return nested;
            }
            return null;
        }

        public static string FindPayloadDir(out string exeFileName)
        {
            exeFileName = null;
            string exeDir = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
            string parentDir = Path.GetDirectoryName(exeDir);
            List<string> cands = new List<string>();
            cands.Add(Path.Combine(exeDir, "payload"));
            cands.Add(exeDir);
            if (!string.IsNullOrEmpty(parentDir))
                cands.Add(Path.Combine(parentDir, "build"));
            cands.Add(Path.GetFullPath("build"));

            string[] required = { "guest.bin", "libEGL.dll", "libGLESv2.dll", "d3dcompiler_47.dll" };
            foreach (string dir in cands)
            {
                if (!Directory.Exists(dir))
                    continue;
                bool ok = true;
                foreach (string req in required)
                {
                    if (!File.Exists(Path.Combine(dir, req)))
                    {
                        ok = false;
                        break;
                    }
                }
                if (!ok) continue;

                if (File.Exists(Path.Combine(dir, "Asphalt6.exe")))
                {
                    exeFileName = "Asphalt6.exe";
                    return dir;
                }
                if (File.Exists(Path.Combine(dir, "asphalt6_win.exe")))
                {
                    exeFileName = "asphalt6_win.exe";
                    return dir;
                }
            }
            return null;
        }

        private static void CopyStreamWithProgress(Stream srcStream, long totalBytes, string dst,
                                                   int basePct, int spanPct, string label,
                                                   ManualResetEventSlim cancelFlag,
                                                   Action<int, string> report)
        {
            byte[] buf = new byte[4 * 1024 * 1024];
            long total = totalBytes > 0 ? totalBytes : 1;
            long copied = 0;

            using (FileStream fsOut = new FileStream(dst, FileMode.Create, FileAccess.Write, FileShare.None))
            {
                int n;
                DateTime lastReport = DateTime.UtcNow;
                while ((n = srcStream.Read(buf, 0, buf.Length)) > 0)
                {
                    if (cancelFlag != null && cancelFlag.IsSet)
                        throw new OperationCanceledException();
                    fsOut.Write(buf, 0, n);
                    copied += n;
                    DateTime now = DateTime.UtcNow;
                    if (report != null && (copied == total || (now - lastReport).TotalMilliseconds >= 75))
                    {
                        lastReport = now;
                        int pct = basePct + (int)((copied * spanPct) / total);
                        report(pct, string.Format("{0} ({1:0.0} / {2:0.0} MB)...",
                               label, copied / (1024.0 * 1024.0), total / (1024.0 * 1024.0)));
                    }
                }
            }
        }

        private static void CopyFileStreaming(string src, string dst, int basePct, int spanPct,
                                              string label, ManualResetEventSlim cancelFlag,
                                              Action<int, string> report)
        {
            FileInfo fi = new FileInfo(src);
            using (FileStream fsIn = new FileStream(src, FileMode.Open, FileAccess.Read, FileShare.Read))
            {
                CopyStreamWithProgress(fsIn, fi.Length, dst, basePct, spanPct, label, cancelFlag, report);
            }
        }

        private static void CopyPayloadItem(Assembly asm, bool embedded, string fallbackDir,
                                            string resName, string diskName, string dst,
                                            int basePct, int spanPct, string label,
                                            ManualResetEventSlim cancelFlag,
                                            Action<int, string> report)
        {
            if (embedded)
            {
                using (Stream rs = asm.GetManifestResourceStream(PayloadPrefix + resName))
                {
                    if (rs == null)
                        throw new FileNotFoundException("Missing embedded payload resource: " + resName);
                    long len = rs.CanSeek ? rs.Length : 1L;
                    CopyStreamWithProgress(rs, len, dst, basePct, spanPct, label, cancelFlag, report);
                }
            }
            else
            {
                CopyFileStreaming(Path.Combine(fallbackDir, diskName), dst, basePct, spanPct, label, cancelFlag, report);
            }
        }

        private static void CopyArchiveEntry(ZipArchive archive, string entryName, string dst,
                                             int basePct, int spanPct, string label,
                                             ManualResetEventSlim cancelFlag,
                                             Action<int, string> report)
        {
            ZipArchiveEntry entry = archive.GetEntry(entryName);
            if (entry == null)
                throw new FileNotFoundException("Missing entry in embedded payload archive: " + entryName);
            using (Stream zs = entry.Open())
            {
                CopyStreamWithProgress(zs, entry.Length, dst, basePct, spanPct, label, cancelFlag, report);
            }
        }

        private static void ExtractPayloadFromArchive(Stream archiveStream, string finalDir,
                                                      string installedExe, string[] auxFiles,
                                                      ManualResetEventSlim cancelFlag,
                                                      Action<int, string> report)
        {
            using (ZipArchive payloadZip = new ZipArchive(archiveStream, ZipArchiveMode.Read))
            {
                CopyArchiveEntry(payloadZip, "Asphalt6.exe", installedExe,
                                 55, 115, "Installing Asphalt6.exe", cancelFlag, report);
                for (int i = 0; i < auxFiles.Length; i++)
                {
                    CopyArchiveEntry(payloadZip, auxFiles[i],
                                     Path.Combine(finalDir, auxFiles[i]),
                                     170 + i * 15, 15, "Installing " + auxFiles[i], cancelFlag, report);
                }
            }
        }

        private static void CreateShortcut(string lnkPath, string targetExe, string args,
                                           string workDir, string description)
        {
            IShellLinkW link = (IShellLinkW)new ShellLink();
            link.SetPath(targetExe);
            if (!string.IsNullOrEmpty(args))
                link.SetArguments(args);
            if (!string.IsNullOrEmpty(workDir))
                link.SetWorkingDirectory(workDir);
            if (!string.IsNullOrEmpty(description))
                link.SetDescription(description);
            link.SetIconLocation(targetExe, 0);

            IPersistFile pf = (IPersistFile)link;
            pf.Save(lnkPath, true);
        }

        public static string RunInstall(InstallJob job, ManualResetEventSlim cancelFlag,
                                        Action<int, string> report)
        {
            if (report != null) report(15, "Validating APK archive...");
            if (!File.Exists(job.ApkPath))
                throw new FileNotFoundException("Selected APK file does not exist: " + job.ApkPath);
            using (ZipArchive apk = ZipFile.OpenRead(job.ApkPath))
            {
                if (apk.GetEntry("res/raw/raw_000.ogg") == null ||
                    apk.GetEntry("res/raw/data.txt") == null ||
                    apk.GetEntry("res/raw/packatc.info") == null ||
                    apk.GetEntry("lib/armeabi-v7a/libasphalt6.so") == null)
                {
                    throw new InvalidDataException("Selected APK does not contain Asphalt 6 Xperia Play resources ('res/raw/raw_000.ogg', 'res/raw/data.txt', 'res/raw/packatc.info', 'lib/armeabi-v7a/libasphalt6.so').");
                }
            }

            string resolvedData = null;
            if (!string.IsNullOrWhiteSpace(job.GamedataDir))
            {
                if (report != null) report(35, "Validating Gameloft gamedata folder...");
                resolvedData = ResolveGamedataDir(job.GamedataDir);
                if (resolvedData == null)
                    throw new DirectoryNotFoundException("Selected gamedata folder is missing required 'file00a.bin' and 'soundinfo.bin'. Leave Gamedata blank to download official data in-game on first launch.");
            }
            else if (report != null)
            {
                report(35, "No gamedata folder selected (will download in-game on first launch)...");
            }

            Assembly asm = Assembly.GetExecutingAssembly();
            Stream rsrcStream = OpenRsrcArchiveStream();
            bool useRsrcZip = rsrcStream != null;
            bool useZip = !useRsrcZip && HasEmbeddedArchive(asm);
            bool useEmbedded = !useRsrcZip && !useZip && HasEmbeddedPayload(asm);
            string exeName = "Asphalt6.exe";
            string payloadDir = null;
            if (!useRsrcZip && !useZip && !useEmbedded)
            {
                payloadDir = FindPayloadDir(out exeName);
                if (payloadDir == null)
                    throw new DirectoryNotFoundException("Could not find embedded payload or runtime payload folder (Asphalt6.exe, guest.bin, ANGLE DLLs).");
            }

            string finalDir = NormalizeInstallPath(job.DestDir);
            if (string.IsNullOrEmpty(finalDir))
                throw new ArgumentException("Please specify a valid destination directory.");

            string dataDestDir = Path.Combine(finalDir, "gamedata");
            string apkExtractDir = Path.Combine(finalDir, "analysis", "apk_extract");
            string udDir = Path.Combine(finalDir, "userdata");
            Directory.CreateDirectory(finalDir);
            Directory.CreateDirectory(apkExtractDir);
            Directory.CreateDirectory(udDir);
            if (resolvedData != null)
                Directory.CreateDirectory(dataDestDir);

            string installedExe = Path.Combine(finalDir, "Asphalt6.exe");
            string[] auxFiles = { "guest.bin", "libEGL.dll", "libGLESv2.dll", "d3dcompiler_47.dll" };
            if (useRsrcZip)
            {
                using (rsrcStream)
                {
                    ExtractPayloadFromArchive(rsrcStream, finalDir, installedExe, auxFiles, cancelFlag, report);
                }
            }
            else if (useZip)
            {
                using (Stream zipStream = asm.GetManifestResourceStream(PayloadZipResource))
                {
                    if (zipStream == null)
                        throw new FileNotFoundException("Missing embedded payload archive resource.");
                    ExtractPayloadFromArchive(zipStream, finalDir, installedExe, auxFiles, cancelFlag, report);
                }
            }
            else
            {
                CopyPayloadItem(asm, useEmbedded, payloadDir, "Asphalt6.exe", exeName, installedExe,
                                55, 115, "Copying Asphalt6.exe", cancelFlag, report);
                for (int i = 0; i < auxFiles.Length; i++)
                {
                    CopyPayloadItem(asm, useEmbedded, payloadDir, auxFiles[i], auxFiles[i],
                                    Path.Combine(finalDir, auxFiles[i]),
                                    170 + i * 15, 15, "Copying " + auxFiles[i], cancelFlag, report);
                }
            }

            if (report != null) report(230, "Extracting APK resources to analysis\\apk_extract...");
            using (ZipArchive apk = ZipFile.OpenRead(job.ApkPath))
            {
                List<ZipArchiveEntry> entries = new List<ZipArchiveEntry>();
                foreach (ZipArchiveEntry e in apk.Entries)
                {
                    if (string.IsNullOrEmpty(e.Name) || e.FullName.EndsWith("/"))
                        continue;
                    if (e.FullName.StartsWith("assets/", StringComparison.Ordinal) ||
                        e.FullName.StartsWith("res/raw/", StringComparison.Ordinal) ||
                        e.FullName.StartsWith("res/drawable-hdpi-v4/gi_", StringComparison.Ordinal) ||
                        e.FullName.StartsWith("res/drawable/gi_", StringComparison.Ordinal))
                    {
                        entries.Add(e);
                    }
                }
                if (entries.Count == 0)
                    throw new InvalidDataException("No assets/ or res/raw/ entries found inside selected APK.");

                string fullExtractRoot = Path.GetFullPath(apkExtractDir) + Path.DirectorySeparatorChar;
                for (int i = 0; i < entries.Count; i++)
                {
                    if (cancelFlag != null && cancelFlag.IsSet)
                        throw new OperationCanceledException();
                    ZipArchiveEntry entry = entries[i];
                    string rel = entry.FullName.Replace('/', Path.DirectorySeparatorChar);
                    string outPath = Path.GetFullPath(Path.Combine(apkExtractDir, rel));
                    if (!outPath.StartsWith(fullExtractRoot, StringComparison.OrdinalIgnoreCase))
                        throw new InvalidDataException("Blocked unsafe path in APK: " + entry.FullName);
                    Directory.CreateDirectory(Path.GetDirectoryName(outPath));
                    entry.ExtractToFile(outPath, true);
                    if (report != null)
                    {
                        int pct = 230 + ((i + 1) * 70) / entries.Count;
                        report(pct, string.Format("Extracting APK ({0}/{1}): {2}", i + 1, entries.Count, entry.FullName));
                    }
                }
            }

            if (resolvedData != null)
            {
                if (report != null) report(300, "Scanning gamedata files...");
                string srcRoot = Path.GetFullPath(resolvedData).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
                string dstRoot = Path.GetFullPath(dataDestDir).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
                string[] dataFiles = Directory.GetFiles(resolvedData, "*", SearchOption.AllDirectories);
                if (dataFiles.Length == 0)
                    throw new InvalidDataException("No files found in selected gamedata folder.");

                long totalBytes = 0;
                for (int i = 0; i < dataFiles.Length; i++)
                    totalBytes += new FileInfo(dataFiles[i]).Length;
                if (totalBytes <= 0) totalBytes = 1;

                long copiedBytes = 0;
                byte[] copyBuf = new byte[1024 * 1024];
                DateTime lastTick = DateTime.UtcNow;
                for (int i = 0; i < dataFiles.Length; i++)
                {
                    if (cancelFlag != null && cancelFlag.IsSet)
                        throw new OperationCanceledException();
                    string srcFile = Path.GetFullPath(dataFiles[i]);
                    if (!srcFile.StartsWith(srcRoot, StringComparison.OrdinalIgnoreCase))
                        continue;
                    string rel = srcFile.Substring(srcRoot.Length);
                    string dstFile = Path.GetFullPath(Path.Combine(dataDestDir, rel));
                    if (!dstFile.StartsWith(dstRoot, StringComparison.OrdinalIgnoreCase))
                        throw new InvalidDataException("Blocked unsafe gamedata path: " + rel);
                    Directory.CreateDirectory(Path.GetDirectoryName(dstFile));

                    using (FileStream fsIn = new FileStream(srcFile, FileMode.Open, FileAccess.Read, FileShare.Read))
                    using (FileStream fsOut = new FileStream(dstFile, FileMode.Create, FileAccess.Write, FileShare.None))
                    {
                        int n;
                        while ((n = fsIn.Read(copyBuf, 0, copyBuf.Length)) > 0)
                        {
                            if (cancelFlag != null && cancelFlag.IsSet)
                                throw new OperationCanceledException();
                            fsOut.Write(copyBuf, 0, n);
                            copiedBytes += n;
                        }
                    }

                    DateTime now = DateTime.UtcNow;
                    if (report != null && (i + 1 == dataFiles.Length || (now - lastTick).TotalMilliseconds >= 75))
                    {
                        lastTick = now;
                        int pct = 300 + (int)((copiedBytes * 670L) / totalBytes);
                        report(pct, string.Format("Copying gamedata ({0}/{1}, {2:0.0} / {3:0.0} MB)...",
                               i + 1, dataFiles.Length, copiedBytes / (1024.0 * 1024.0), totalBytes / (1024.0 * 1024.0)));
                    }
                }
            }
            else if (report != null)
            {
                report(970, "Skipping gamedata copy (will download in-game on first launch)...");
            }

            if (report != null) report(980, "Creating shortcuts...");
            string dbgShortcut = Path.Combine(finalDir, "Asphalt6 - Debug Logs.lnk");
            CreateShortcut(dbgShortcut, installedExe, "--debug-log", finalDir,
                           "Run Asphalt 6: Adrenaline HD and save asphalt6_debug.log in this folder for bug reports");

            if (job.CreateDesktopShortcut)
            {
                string desktop = Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);
                if (!string.IsNullOrEmpty(desktop))
                {
                    CreateShortcut(Path.Combine(desktop, "Asphalt 6 Adrenaline HD.lnk"), installedExe, null,
                                   finalDir, "Play Asphalt 6: Adrenaline HD");
                }
            }

            if (report != null) report(1000, "Installation complete!");
            return finalDir;
        }
    }

    internal sealed class InstallerForm : Form
    {
        private TextBox txtApk;
        private TextBox txtGamedata;
        private TextBox txtDest;
        private Button btnApk;
        private Button btnGamedata;
        private Button btnDest;
        private Label lblPreview;
        private CheckBox chkDesktop;
        private ProgressBar progressBar;
        private Label lblStatus;
        private Button btnInstall;
        private Button btnCopyPath;
        private Button btnClose;

        private bool updatingDest;
        private bool installing;
        private string completedDir;
        private ManualResetEventSlim cancelFlag = new ManualResetEventSlim(false);

        public InstallerForm()
        {
            Text = "Asphalt 6: Adrenaline HD - Installer";
            ClientSize = new Size(620, 392);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            Font = new Font("Segoe UI", 9F, FontStyle.Regular, GraphicsUnit.Point);
            AutoScaleMode = AutoScaleMode.Dpi;
            try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }

            Label lblTitle = new Label();
            lblTitle.Text = "Asphalt 6: Adrenaline HD - Native PC Setup";
            lblTitle.Font = new Font("Segoe UI", 13F, FontStyle.Bold, GraphicsUnit.Point);
            lblTitle.Location = new Point(20, 14);
            lblTitle.Size = new Size(560, 28);
            Controls.Add(lblTitle);

            Label lblSub = new Label();
            lblSub.Text = "Select your Xperia Play APK (v3.7.0) and install folder. Gamedata is optional.";
            lblSub.Location = new Point(20, 44);
            lblSub.Size = new Size(580, 20);
            Controls.Add(lblSub);

            txtApk = AddRow("APK File (.apk):", 76, "", out btnApk);
            txtGamedata = AddRow("Gamedata (Opt.):", 120, "", out btnGamedata);

            Label lblDataHint = new Label();
            lblDataHint.Text = "Leave blank to download official data in-game from Gameloft servers on first launch.";
            lblDataHint.ForeColor = SystemColors.GrayText;
            lblDataHint.Location = new Point(142, 147);
            lblDataHint.Size = new Size(458, 18);
            Controls.Add(lblDataHint);

            txtDest = AddRow("Install Folder:", 174, "C:\\Games\\Asphalt6", out btnDest);

            lblPreview = new Label();
            lblPreview.Text = "Final path: C:\\Games\\Asphalt6";
            lblPreview.Location = new Point(142, 202);
            lblPreview.Size = new Size(458, 20);
            lblPreview.AutoEllipsis = true;
            Controls.Add(lblPreview);

            chkDesktop = new CheckBox();
            chkDesktop.Text = "Create Desktop shortcut";
            chkDesktop.Checked = true;
            chkDesktop.Location = new Point(142, 232);
            chkDesktop.Size = new Size(240, 22);
            Controls.Add(chkDesktop);

            progressBar = new ProgressBar();
            progressBar.Location = new Point(20, 270);
            progressBar.Size = new Size(580, 22);
            progressBar.Minimum = 0;
            progressBar.Maximum = 1000;
            Controls.Add(progressBar);

            lblStatus = new Label();
            lblStatus.Text = "Ready. \"Asphalt6 - Debug Logs.lnk\" will be placed inside the game folder.";
            lblStatus.Location = new Point(20, 300);
            lblStatus.Size = new Size(580, 20);
            lblStatus.AutoEllipsis = true;
            Controls.Add(lblStatus);

            btnCopyPath = new Button();
            btnCopyPath.Text = "Copy Path";
            btnCopyPath.Location = new Point(20, 340);
            btnCopyPath.Size = new Size(106, 30);
            btnCopyPath.Visible = false;
            btnCopyPath.Click += OnCopyPathClick;
            Controls.Add(btnCopyPath);

            btnInstall = new Button();
            btnInstall.Text = "Install";
            btnInstall.Location = new Point(410, 340);
            btnInstall.Size = new Size(92, 30);
            btnInstall.Click += OnInstallClick;
            AcceptButton = btnInstall;
            Controls.Add(btnInstall);

            btnClose = new Button();
            btnClose.Text = "Close";
            btnClose.Location = new Point(508, 340);
            btnClose.Size = new Size(92, 30);
            btnClose.Click += OnCloseClick;
            Controls.Add(btnClose);

            btnApk.Click += delegate { BrowseApk(); };
            btnGamedata.Click += delegate { BrowseGamedata(); };
            btnDest.Click += delegate { BrowseDestFolder(); };
            txtDest.TextChanged += delegate { if (!updatingDest) UpdateDestPreview(); };
            FormClosing += OnFormClosing;
        }

        private TextBox AddRow(string labelText, int y, string defaultVal, out Button btn)
        {
            Label lbl = new Label();
            lbl.Text = labelText;
            lbl.Location = new Point(20, y + 3);
            lbl.Size = new Size(120, 20);
            Controls.Add(lbl);

            TextBox tb = new TextBox();
            tb.Text = defaultVal;
            tb.Location = new Point(142, y);
            tb.Size = new Size(360, 23);
            Controls.Add(tb);

            btn = new Button();
            btn.Text = "Browse...";
            btn.Location = new Point(510, y - 1);
            btn.Size = new Size(90, 25);
            Controls.Add(btn);
            return tb;
        }

        private void BrowseApk()
        {
            using (OpenFileDialog dlg = new OpenFileDialog())
            {
                dlg.Title = "Select Asphalt 6 Xperia Play APK File";
                dlg.Filter = "Android APK (*.apk)|*.apk|All Files (*.*)|*.*";
                if (dlg.ShowDialog(this) == DialogResult.OK)
                {
                    txtApk.Text = dlg.FileName;
                    AutoFillGamedataNeighbor(Path.GetDirectoryName(dlg.FileName));
                }
            }
        }

        private void AutoFillGamedataNeighbor(string apkDir)
        {
            if (string.IsNullOrEmpty(apkDir) || !string.IsNullOrWhiteSpace(txtGamedata.Text))
                return;
            string found = InstallerEngine.ResolveGamedataDir(apkDir);
            if (!string.IsNullOrEmpty(found))
                txtGamedata.Text = found;
        }

        private void BrowseGamedata()
        {
            using (FolderBrowserDialog dlg = new FolderBrowserDialog())
            {
                dlg.Description = "Select downloaded Gameloft 'gamedata' folder (contains file00a.bin & soundinfo.bin)";
                dlg.ShowNewFolderButton = false;
                string cur = txtGamedata.Text.Trim();
                if (!string.IsNullOrEmpty(cur) && Directory.Exists(cur))
                    dlg.SelectedPath = cur;
                if (dlg.ShowDialog(this) == DialogResult.OK)
                    txtGamedata.Text = dlg.SelectedPath;
            }
        }

        private void BrowseDestFolder()
        {
            using (FolderBrowserDialog dlg = new FolderBrowserDialog())
            {
                dlg.Description = "Select Install Base Folder (Asphalt6 will be added)";
                dlg.ShowNewFolderButton = true;
                string cur = txtDest.Text.Trim();
                if (!string.IsNullOrEmpty(cur) && Directory.Exists(cur))
                    dlg.SelectedPath = cur;
                if (dlg.ShowDialog(this) == DialogResult.OK)
                {
                    updatingDest = true;
                    txtDest.Text = InstallerEngine.NormalizeInstallPath(dlg.SelectedPath);
                    updatingDest = false;
                    UpdateDestPreview();
                }
            }
        }

        private void UpdateDestPreview()
        {
            string norm = InstallerEngine.NormalizeInstallPath(txtDest.Text);
            lblPreview.Text = string.IsNullOrEmpty(norm)
                ? "Final path: (select a folder)"
                : "Final path: " + norm;
        }

        private void SetBusy(bool busy)
        {
            installing = busy;
            Control[] inputs = { txtApk, btnApk, txtGamedata, btnGamedata,
                                 txtDest, btnDest, chkDesktop, btnInstall };
            foreach (Control c in inputs)
                c.Enabled = !busy;
            btnClose.Text = busy ? "Cancel" : "Close";
        }

        private void OnInstallClick(object sender, EventArgs e)
        {
            if (installing) return;
            if (string.IsNullOrWhiteSpace(txtApk.Text) ||
                string.IsNullOrWhiteSpace(txtDest.Text))
            {
                MessageBox.Show(this, "Please select the APK file and installation folder.",
                                "Asphalt 6: Adrenaline HD Installer", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }

            string normalized = InstallerEngine.NormalizeInstallPath(txtDest.Text);
            updatingDest = true;
            txtDest.Text = normalized;
            updatingDest = false;
            UpdateDestPreview();

            InstallJob job = new InstallJob();
            job.ApkPath = txtApk.Text.Trim();
            job.GamedataDir = txtGamedata.Text != null ? txtGamedata.Text.Trim() : "";
            job.DestDir = normalized;
            job.CreateDesktopShortcut = chkDesktop.Checked;
            bool hasLocalGamedata = !string.IsNullOrWhiteSpace(job.GamedataDir);

            cancelFlag.Reset();
            btnCopyPath.Visible = false;
            progressBar.Value = 0;
            SetBusy(true);

            Thread t = new Thread(delegate()
            {
                string resultDir = null;
                Exception error = null;
                try
                {
                    resultDir = InstallerEngine.RunInstall(job, cancelFlag, delegate(int pct, string text)
                    {
                        if (IsDisposed) return;
                        try
                        {
                            BeginInvoke((MethodInvoker)delegate
                            {
                                if (pct >= 0 && pct <= 1000) progressBar.Value = pct;
                                lblStatus.Text = text ?? "";
                            });
                        }
                        catch { }
                    });
                }
                catch (Exception ex)
                {
                    error = ex;
                }

                if (IsDisposed) return;
                try
                {
                    BeginInvoke((MethodInvoker)delegate
                    {
                        SetBusy(false);
                        if (error == null && !string.IsNullOrEmpty(resultDir))
                        {
                            completedDir = resultDir;
                            btnCopyPath.Visible = true;
                            progressBar.Value = 1000;
                            lblStatus.Text = "Installation complete!";
                            MessageBox.Show(this,
                                hasLocalGamedata
                                    ? string.Format("Asphalt 6: Adrenaline HD installed cleanly to:\n{0}\n\nTo report issues, run \"Asphalt6 - Debug Logs\" inside the game folder to save asphalt6_debug.log.", resultDir)
                                    : string.Format("Asphalt 6: Adrenaline HD installed cleanly to:\n{0}\n\nNo gamedata folder was copied. Launch Asphalt6.exe to download the official game data from Gameloft servers on first launch.\n\nTo report issues, run \"Asphalt6 - Debug Logs\" inside the game folder.", resultDir),
                                "Installation Complete", MessageBoxButtons.OK, MessageBoxIcon.Information);
                        }
                        else if (error is OperationCanceledException)
                        {
                            progressBar.Value = 0;
                            lblStatus.Text = "Installation cancelled.";
                        }
                        else
                        {
                            progressBar.Value = 0;
                            lblStatus.Text = "Installation failed.";
                            MessageBox.Show(this, error != null ? error.Message : "Unknown error",
                                            "Asphalt 6: Adrenaline HD Setup Error", MessageBoxButtons.OK, MessageBoxIcon.Error);
                        }
                    });
                }
                catch { }
            });
            t.IsBackground = true;
            t.SetApartmentState(ApartmentState.STA);
            t.Start();
        }

        private void OnCopyPathClick(object sender, EventArgs e)
        {
            if (!string.IsNullOrEmpty(completedDir))
            {
                Clipboard.SetText(completedDir);
                lblStatus.Text = "Copied path: " + completedDir;
            }
        }

        private void OnCloseClick(object sender, EventArgs e)
        {
            if (installing)
            {
                cancelFlag.Set();
                lblStatus.Text = "Cancelling...";
            }
            else
            {
                Close();
            }
        }

        private void OnFormClosing(object sender, FormClosingEventArgs e)
        {
            if (installing)
            {
                cancelFlag.Set();
                e.Cancel = true;
            }
        }
    }

    internal static class Program
    {
        [STAThread]
        private static int Main(string[] args)
        {
            if (args != null && args.Length > 0)
            {
                string apk = null, gamedata = "", dest = null;
                bool desktop = true;
                bool silent = false;
                for (int i = 0; i < args.Length; i++)
                {
                    if (args[i] == "--apk" && i + 1 < args.Length) apk = args[++i];
                    else if (args[i] == "--gamedata" && i + 1 < args.Length) gamedata = args[++i];
                    else if (args[i] == "--dest" && i + 1 < args.Length) dest = args[++i];
                    else if (args[i] == "--no-desktop" || args[i] == "--no-shortcut") desktop = false;
                    else if (args[i] == "--silent") silent = true;
                    else if (args[i] == "--help" || args[i] == "-h") return 0;
                }
                if (!string.IsNullOrEmpty(apk) && !string.IsNullOrEmpty(dest))
                {
                    try
                    {
                        InstallJob job = new InstallJob();
                        job.ApkPath = apk;
                        job.GamedataDir = gamedata;
                        job.DestDir = dest;
                        job.CreateDesktopShortcut = desktop;
                        InstallerEngine.RunInstall(job, null, null);
                        return 0;
                    }
                    catch (Exception ex)
                    {
                        if (!silent)
                            MessageBox.Show(ex.Message, "Asphalt 6: Adrenaline HD Setup Error",
                                            MessageBoxButtons.OK, MessageBoxIcon.Error);
                        Console.Error.WriteLine(ex.Message);
                        return 1;
                    }
                }
            }

            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new InstallerForm());
            return 0;
        }
    }
}
