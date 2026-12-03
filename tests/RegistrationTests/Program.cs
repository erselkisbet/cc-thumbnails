using CCThumbnails.Core;
using Microsoft.Win32;

var testRoot = @"Software\CCThumbnails.Tests\" + Guid.NewGuid().ToString("N");
var testDir = Path.Combine(Path.GetFullPath(args[0]), Guid.NewGuid().ToString("N"));
Directory.CreateDirectory(testDir);
File.WriteAllText(Path.Combine(testDir, "CCThumbnails.Provider.dll"), "test");
var journal = Path.Combine(testDir, "state", "registration.json");
var handlerKey = testRoot + @"\.psd\shellex\" + Registration.HandlerId;
void Check(bool condition, string description) { if (!condition) throw new Exception(description); }
try
{
    using (var key = Registry.CurrentUser.CreateSubKey(handlerKey)) key.SetValue("", "original-provider");
    using (var key = Registry.CurrentUser.CreateSubKey(testRoot + @"\.psd")) key.SetValue("", "Photoshop.Test");
    using (var key = Registry.CurrentUser.CreateSubKey(testRoot + @"\Photoshop.Test")) key.SetValue("typeoverlay", "original-icon");
    using (var registration = new Registration(testDir, testRoot, journal))
    {
        registration.Install();
        Check(registration.IsEnabled("photoshop") && registration.IsEnabled("illustrator"), "Both applications enabled");
        registration.Apply(false, true);
        Check(!registration.IsEnabled("photoshop") && registration.IsEnabled("illustrator"), "Independent toggles");
        registration.Install();
        Check(!registration.IsEnabled("photoshop") && registration.IsEnabled("illustrator"), "Upgrade preserves disabled groups");
        registration.Apply(new Dictionary<string,bool> { ["indesign"] = true, ["premiere"] = true, ["aftereffects"] = true });
        Check(registration.IsEnabled("indesign") && registration.IsEnabled("premiere") && registration.IsEnabled("aftereffects"), "New application registrations");
        using var sidecar = Registry.CurrentUser.OpenSubKey(testRoot + @"\CLSID\" + Registration.SidecarClassId);
        Check((int?)sidecar?.GetValue("DisableProcessIsolation") == 1, "Path-based provider registration");
    }
    // Installing from another folder (e.g. taking over from a portable copy) keeps every
    // group's choice and points all registrations, including badge paths, at the new copy.
    var movedDir = Path.Combine(testDir, "installed");
    Directory.CreateDirectory(movedDir);
    File.WriteAllText(Path.Combine(movedDir, "CCThumbnails.Provider.dll"), "test");
    using (var moved = new Registration(movedDir, testRoot, journal))
    {
        moved.Install();
        Check(!moved.IsEnabled("photoshop") && moved.IsEnabled("illustrator") && moved.IsEnabled("indesign") && moved.IsEnabled("aftereffects"), "Takeover preserves all groups");
        using var server = Registry.CurrentUser.OpenSubKey(testRoot + @"\CLSID\" + Registration.ClassId + @"\InprocServer32");
        Check((string?)server?.GetValue("") == moved.ProviderPath, "Takeover moves provider path");
        using var indd = Registry.CurrentUser.OpenSubKey(testRoot + @"\.indd");
        Check(((string?)indd?.GetValue("TypeOverlay"))?.Contains(movedDir, StringComparison.OrdinalIgnoreCase) == true, "Takeover moves badge path");
    }
    using (var key = Registry.CurrentUser.OpenSubKey(handlerKey)) Check((string?)key?.GetValue("") == "original-provider", "Previous provider restored");
    using (var key = Registry.CurrentUser.OpenSubKey(testRoot + @"\Photoshop.Test")) Check((string?)key?.GetValue("TypeOverlay") == "original-icon", "Case-insensitive overlay value restored");
    using (var registration = new Registration(testDir, testRoot, journal)) registration.Apply(true, true);
    using (var key = Registry.CurrentUser.CreateSubKey(handlerKey)) key.SetValue("", "new-external-provider");
    using (var registration = new Registration(testDir, testRoot, journal)) registration.Uninstall();
    using (var key = Registry.CurrentUser.OpenSubKey(handlerKey)) Check((string?)key?.GetValue("") == "new-external-provider", "External changes preserved");
    using (var key = Registry.CurrentUser.OpenSubKey(testRoot + @"\.ai")) Check(key is null, "Created association keys removed");
    using (var key = Registry.CurrentUser.OpenSubKey(testRoot + @"\CLSID")) Check(key is null, "COM registration removed");
    Check(!File.Exists(journal), "Registration journal removed");
    Console.WriteLine("PASS: Independent toggles, upgrade preferences, journal persistence, provider and overlay restoration, external changes, portable takeover, uninstall cleanup.");
    return 0;
}
finally
{
    Registry.CurrentUser.DeleteSubKeyTree(testRoot, false);
    using (var parent = Registry.CurrentUser.OpenSubKey(@"Software\CCThumbnails.Tests"))
    {
        if (parent?.SubKeyCount == 0 && parent.ValueCount == 0) Registry.CurrentUser.DeleteSubKey(@"Software\CCThumbnails.Tests", false);
    }
    Directory.Delete(testDir, true);
}
