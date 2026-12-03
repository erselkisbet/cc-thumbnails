using Microsoft.Win32;
using System.Runtime.InteropServices;
using System.Text.Json;

namespace CCThumbnails.Core;

public sealed record ValueSnapshot(string Key, string Name, bool Existed, string? Previous, string Written, RegistryValueKind Kind = RegistryValueKind.String);
public sealed class RegistrationState
{
    public Dictionary<string, List<ValueSnapshot>> Groups { get; set; } = [];
    public List<string> CreatedKeys { get; set; } = [];
}

// All writes are scoped to HKCU. The journal is persisted BEFORE a registry write.
// Restore uses compare-before-restore so later changes by another tool survive.
public sealed class Registration : IDisposable
{
    public const string ClassId = "{7767D830-15C5-4BB8-A231-4E57F335A819}";
    public const string SidecarClassId = "{28514B21-93AB-4B63-B8E3-89D21BB3F119}";
    public static string HandlerFor(string group) => group is "premiere" or "aftereffects" ? SidecarClassId : ClassId;
    public const string HandlerId = "{E357FCCD-A995-4576-B01F-234630154E96}";
    private readonly RegistryKey root;
    private readonly string classes;
    private readonly string stateFile;
    private readonly string installDirectory;
    private readonly Mutex mutex;
    private RegistrationState state;
    public static string DataDirectory => Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "CC Thumbnails");
    public string ProviderPath => Path.Combine(installDirectory, "CCThumbnails.Provider.dll");

    public Registration(string directory, string? testRegistryRoot = null, string? testStateFile = null)
    {
        installDirectory = Path.GetFullPath(directory);
        classes = testRegistryRoot ?? @"Software\Classes";
        stateFile = testStateFile ?? Path.Combine(DataDirectory, "registration.json");
        root = RegistryKey.OpenBaseKey(RegistryHive.CurrentUser, RegistryView.Registry64);
        mutex = new Mutex(false, testRegistryRoot is null ? @"Local\CCThumbnails.Registration" : null);
        try
        {
            try { if (!mutex.WaitOne(TimeSpan.FromSeconds(10))) throw new IOException("Another settings operation is in progress."); }
            catch (AbandonedMutexException) { /* Journal recovery remains safe. */ }
            state = File.Exists(stateFile)
                ? JsonSerializer.Deserialize<RegistrationState>(File.ReadAllText(stateFile)) ?? throw new IOException("Invalid registration journal.")
                : new RegistrationState();
        }
        catch { mutex.Dispose(); root.Dispose(); throw; }
    }

    public bool IsEnabled(string group) => Extensions(group).All(ext =>
        string.Equals(Read($@"{classes}\{ext}\shellex\{HandlerId}", ""), HandlerFor(group), StringComparison.OrdinalIgnoreCase));

    public void Install(bool photoshop = true, bool illustrator = true)
    {
        if (!File.Exists(ProviderPath)) throw new FileNotFoundException("The thumbnail provider is missing. Reinstall CC Thumbnails.", ProviderPath);
        // On upgrade or when taking over from a portable copy, keep every group's current
        // choice and rewrite it so all values (including badge paths) point to this copy.
        var existing = state.Groups.ContainsKey("provider");
        var enabled = new Dictionary<string, bool>
        {
            ["photoshop"] = existing ? IsEnabled("photoshop") : photoshop,
            ["illustrator"] = existing ? IsEnabled("illustrator") : illustrator,
            ["indesign"] = existing && IsEnabled("indesign"),
            ["premiere"] = existing && IsEnabled("premiere"),
            ["aftereffects"] = existing && IsEnabled("aftereffects"),
        };
        EnsureProvider();
        foreach (var pair in enabled) SetEnabled(pair.Key, pair.Value);
        NotifyShell();
    }

    public void Apply(bool photoshop, bool illustrator)
        => Apply(new Dictionary<string, bool> { ["photoshop"] = photoshop, ["illustrator"] = illustrator });

    public void Apply(IReadOnlyDictionary<string, bool> enabled)
    {
        if (!File.Exists(ProviderPath)) throw new FileNotFoundException("The thumbnail provider is missing.", ProviderPath);
        EnsureProvider();
        foreach (var pair in enabled) SetEnabled(pair.Key, pair.Value);
        NotifyShell();
    }

    private void EnsureProvider()
    {
        var key = $@"{classes}\CLSID\{ClassId}";
        Write("provider", key, "", "CC Thumbnails");
        Write("provider", key + @"\InprocServer32", "", ProviderPath);
        // Free-threaded activation keeps Windows.Data.Pdf async waits off the STA.
        Write("provider", key + @"\InprocServer32", "ThreadingModel", "Free");
        var sidecar = $@"{classes}\CLSID\{SidecarClassId}";
        Write("provider", sidecar, "", "CC Thumbnails adjacent previews");
        Write("provider", sidecar + @"\InprocServer32", "", ProviderPath);
        Write("provider", sidecar + @"\InprocServer32", "ThreadingModel", "Free");
        Write("provider", sidecar, "DisableProcessIsolation", "1", RegistryValueKind.DWord);
    }

    public void SetEnabled(string group, bool enabled)
    {
        var extensions = Extensions(group);
        if (!enabled) { Restore(group); return; }
        foreach (var extension in extensions)
        {
            Write(group, $@"{classes}\{extension}\shellex\{HandlerId}", "", HandlerFor(group));
            var progId = CurrentProgId(extension);
            // A generic viewer can share one ProgID across many unrelated types.
            // Do not put an Adobe badge on every file handled by that viewer.
            var application = group switch { "photoshop" => "Photoshop", "illustrator" => "Illustrator", "indesign" => "InDesign", "premiere" => "Premiere", _ => "AfterEffects" };
            if (!string.IsNullOrWhiteSpace(progId) && !progId.Contains(application, StringComparison.OrdinalIgnoreCase)) continue;
            // Set an overlay for the effective ProgID, without changing Open With.
            // With no association, the extension key itself carries type metadata.
            var typeKey = $@"{classes}\{(string.IsNullOrWhiteSpace(progId) ? extension : progId)}";
            Write(group, typeKey, "TypeOverlay", IconFor(group));
        }
    }

    public void Uninstall()
    {
        foreach (var group in state.Groups.Keys.ToArray()) Restore(group);
        PruneKeys();
        if (File.Exists(stateFile)) File.Delete(stateFile);
        if (File.Exists(stateFile + ".tmp")) File.Delete(stateFile + ".tmp");
        if (Directory.Exists(Path.GetDirectoryName(stateFile)) && !Directory.EnumerateFileSystemEntries(Path.GetDirectoryName(stateFile)!).Any())
            Directory.Delete(Path.GetDirectoryName(stateFile)!);
        NotifyShell();
    }

    private static string[] Extensions(string group) => group switch
    {
        "photoshop" => [".psd", ".psb"],
        "illustrator" => [".ai"],
        "indesign" => [".indd", ".indt"],
        "premiere" => [".prproj"],
        "aftereffects" => [".aep", ".aepx", ".aet"],
        _ => throw new ArgumentException("Unknown application group.", nameof(group))
    };

    private string? CurrentProgId(string extension)
    {
        if (classes != @"Software\Classes") return Read($@"{classes}\{extension}", "");
        using var userChoice = root.OpenSubKey($@"Software\Microsoft\Windows\CurrentVersion\Explorer\FileExts\{extension}\UserChoice");
        var choice = userChoice?.GetValue("ProgId") as string;
        if (!string.IsNullOrWhiteSpace(choice)) return choice;
        using var merged = RegistryKey.OpenBaseKey(RegistryHive.ClassesRoot, RegistryView.Registry64);
        using var key = merged.OpenSubKey(extension);
        return key?.GetValue("") as string;
    }

    private string IconFor(string group)
    {
        if (classes == @"Software\Classes")
        {
            var exe = group switch { "photoshop" => "Photoshop.exe", "illustrator" => "Illustrator.exe", "indesign" => "InDesign.exe", "premiere" => "Adobe Premiere Pro.exe", _ => "AfterFX.exe" };
            foreach (var hive in new[] { RegistryHive.CurrentUser, RegistryHive.LocalMachine })
            {
                using var baseKey = RegistryKey.OpenBaseKey(hive, RegistryView.Registry64);
                using var app = baseKey.OpenSubKey($@"Software\Microsoft\Windows\CurrentVersion\App Paths\{exe}");
                var path = (app?.GetValue("") as string)?.Trim('"');
                if (path is not null && File.Exists(path)) return $"\"{path}\",0";
            }
        }
        // Original letter badges, not redistributed Adobe artwork.
        var icon = group switch { "photoshop" => 101, "illustrator" => 102, "indesign" => 103, "premiere" => 104, _ => 105 };
        return $"\"{ProviderPath}\",-{icon}";
    }

    private string? Read(string key, string name)
    {
        using var opened = root.OpenSubKey(key);
        return Convert.ToString(opened?.GetValue(name, null, RegistryValueOptions.DoNotExpandEnvironmentNames));
    }

    private void Write(string group, string key, string name, string value, RegistryValueKind kind = RegistryValueKind.String)
    {
        if (!state.Groups.TryGetValue(group, out var list)) state.Groups[group] = list = [];
        var existing = list.FindIndex(x => string.Equals(x.Key, key, StringComparison.OrdinalIgnoreCase) && string.Equals(x.Name, name, StringComparison.OrdinalIgnoreCase));
        using (var opened = root.OpenSubKey(key))
        {
            var present = opened?.GetValueNames().Contains(name, StringComparer.OrdinalIgnoreCase) == true;
            // These shell values are REG_SZ. Refuse unexpected types rather than corrupting them.
            if (present && opened!.GetValueKind(name) != kind)
                throw new IOException($"Cannot replace non-string registry value: {key}\\{name}");
            if (existing < 0)
                list.Add(new(key, name, present, Read(key, name), value, kind));
            else
            {
                var previous = list[existing];
                if (Read(key, name) != previous.Written)
                    list[existing] = new(key, name, present, Read(key, name), value, kind);
                else list[existing] = previous with { Written = value };
            }
        }
        var parts = key.Split('\\');
        for (var i = 1; i <= parts.Length; i++)
        {
            var parent = string.Join("\\", parts.Take(i));
            using var check = root.OpenSubKey(parent);
            if (check is null && !state.CreatedKeys.Contains(parent)) state.CreatedKeys.Add(parent);
        }
        Save();
        using var writable = root.CreateSubKey(key, true);
        writable.SetValue(name, kind == RegistryValueKind.DWord ? int.Parse(value) : value, kind);
    }

    private void Restore(string group)
    {
        if (!state.Groups.TryGetValue(group, out var list)) return;
        foreach (var entry in list.AsEnumerable().Reverse())
        {
            using var key = root.OpenSubKey(entry.Key, true);
            if (key is null || Convert.ToString(key.GetValue(entry.Name)) != entry.Written) continue;
            if (entry.Existed) key.SetValue(entry.Name, entry.Kind == RegistryValueKind.DWord ? int.Parse(entry.Previous!) : entry.Previous ?? "", entry.Kind);
            else key.DeleteValue(entry.Name, false);
        }
        state.Groups.Remove(group);
        PruneKeys(); Save();
    }

    private void PruneKeys()
    {
        foreach (var key in state.CreatedKeys.OrderByDescending(x => x.Length).ToArray())
        {
            bool empty;
            using (var opened = root.OpenSubKey(key)) empty = opened is null || (opened.SubKeyCount == 0 && opened.ValueCount == 0);
            if (!empty) continue;
            root.DeleteSubKey(key, false);
            state.CreatedKeys.Remove(key);
        }
    }

    private void Save()
    {
        Directory.CreateDirectory(Path.GetDirectoryName(stateFile)!);
        var pending = stateFile + ".tmp";
        using (var file = new FileStream(pending, FileMode.Create, FileAccess.Write, FileShare.None, 4096, FileOptions.WriteThrough))
            JsonSerializer.Serialize(file, state, new JsonSerializerOptions { WriteIndented = true });
        File.Move(pending, stateFile, true);
    }

    [DllImport("shell32.dll")] private static extern void SHChangeNotify(uint eventId, uint flags, IntPtr item1, IntPtr item2);
    public static void NotifyShell() => SHChangeNotify(0x08000000, 0, IntPtr.Zero, IntPtr.Zero);
    public void Dispose() { mutex.ReleaseMutex(); mutex.Dispose(); root.Dispose(); }
}
