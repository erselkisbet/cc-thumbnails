using CCThumbnails.Core;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media.Imaging;
using System.Diagnostics;
using Windows.Storage.Pickers;

namespace CCThumbnails.Settings;
public sealed partial class MainWindow : Window
{
    private bool loading = true;
    private async void OnClearCache(object sender, RoutedEventArgs e)
    {
        var dialog = new ContentDialog
        {
            XamlRoot = Root.XamlRoot,
            Title = "Clear Explorer thumbnail cache?",
            Content = "This clears cached thumbnails for all file types for your Windows account. Windows will rebuild them as you browse. Your original files are unaffected.",
            PrimaryButtonText = "Clear cache", CloseButtonText = "Cancel",
            DefaultButton = ContentDialogButton.Close
        };
        if (await dialog.ShowAsync() != ContentDialogResult.Primary) return;
        ClearCacheButton.IsEnabled = false;
        try
        {
            var directory = Path.GetFullPath(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Microsoft", "Windows", "Explorer"));
            var result = await Task.Run(() =>
            {
                int removed = 0, locked = 0;
                if (!Directory.Exists(directory)) return (removed, locked);
                foreach (var file in Directory.EnumerateFiles(directory, "thumbcache_*.db", SearchOption.TopDirectoryOnly))
                {
                    if (!string.Equals(Path.GetDirectoryName(Path.GetFullPath(file)), directory, StringComparison.OrdinalIgnoreCase)) continue;
                    try { File.Delete(file); removed++; }
                    catch (IOException) { locked++; }
                    catch (UnauthorizedAccessException) { locked++; }
                }
                return (removed, locked);
            });
            Registration.NotifyShell();
            ShowStatus(result.locked == 0 ? "Thumbnail cache cleared" : "Some cache files are in use",
                result.locked == 0 ? $"Removed {result.removed} cache files. Reopen your folder to regenerate thumbnails."
                : $"Removed {result.removed} cache files; {result.locked} could not be cleared. Close Explorer windows and try again, or use Windows Disk Cleanup’s Thumbnails option.",
                result.locked == 0 ? InfoBarSeverity.Success : InfoBarSeverity.Warning);
        }
        catch (Exception error) { ShowStatus("Could not clear cache", error.Message, InfoBarSeverity.Error); }
        finally { ClearCacheButton.IsEnabled = true; }
    }
    public MainWindow()
    {
        InitializeComponent();
        AppWindow.SetIcon(Path.Combine(AppContext.BaseDirectory, "Assets", "app.ico"));
        Root.ActualThemeChanged += OnActualThemeChanged;
        Root.Loaded += (_, _) => UpdateTitleBarTheme();
        Root.Loaded += SetInitialWindowSize;
        Activated += (_, _) => UpdateTitleBarTheme();
        UpdateTitleBarTheme();
        AppWindow.Resize(new Windows.Graphics.SizeInt32(760, 740));
        try
        {
            using var registration = new Registration(AppContext.BaseDirectory);
            PhotoshopToggle.IsOn = registration.IsEnabled("photoshop");
            IllustratorToggle.IsOn = registration.IsEnabled("illustrator");
            InDesignToggle.IsOn = registration.IsEnabled("indesign"); PremiereToggle.IsOn = registration.IsEnabled("premiere"); AfterEffectsToggle.IsOn = registration.IsEnabled("aftereffects");
        }
        catch (Exception error) { ShowStatus("Settings could not be read", error.Message, InfoBarSeverity.Error); }
        loading = false;
    }
    private void OnActualThemeChanged(FrameworkElement sender, object args) => UpdateTitleBarTheme();

    private void SetInitialWindowSize(object sender, RoutedEventArgs args)
    {
        Root.Loaded -= SetInitialWindowSize;
        // Measure the collapsed main view in logical pixels, then account for display scaling
        // and native window chrome. Smaller screens retain scrolling and manual resizing.
        double scale = Root.XamlRoot.RasterizationScale;
        var workArea = Microsoft.UI.Windowing.DisplayArea.GetFromWindowId(
            AppWindow.Id, Microsoft.UI.Windowing.DisplayAreaFallback.Nearest).WorkArea;
        int chromeWidth = AppWindow.Size.Width - AppWindow.ClientSize.Width;
        int chromeHeight = AppWindow.Size.Height - AppWindow.ClientSize.Height;
        int width = Math.Min((int)Math.Ceiling(760 * scale), workArea.Width - chromeWidth);
        Root.Measure(new Windows.Foundation.Size(width / scale, double.PositiveInfinity));
        int height = Math.Min((int)Math.Ceiling((Root.DesiredSize.Height + 8) * scale), workArea.Height - chromeHeight);
        AppWindow.ResizeClient(new Windows.Graphics.SizeInt32(width, height));
        var position = AppWindow.Position;
        AppWindow.Move(new Windows.Graphics.PointInt32(
            Math.Clamp(position.X, workArea.X, workArea.X + workArea.Width - AppWindow.Size.Width),
            Math.Clamp(position.Y, workArea.Y, workArea.Y + workArea.Height - AppWindow.Size.Height)));
    }

    private void UpdateTitleBarTheme()
    {
        // Keep native caption controls and accessibility behavior; follow WinUI's system theme.
        int dark = Root.ActualTheme == ElementTheme.Dark ? 1 : 0;
        DwmSetWindowAttribute(WinRT.Interop.WindowNative.GetWindowHandle(this), 20, ref dark, sizeof(int));
    }

    [System.Runtime.InteropServices.DllImport("dwmapi.dll")]
    private static extern int DwmSetWindowAttribute(IntPtr window, int attribute, ref int value, int size);

    private void OnToggleChanged(object sender, RoutedEventArgs e)
    {
        if (!loading && ApplyButton is not null) ApplyButton.IsEnabled = true;
    }
    private void OnApply(object sender, RoutedEventArgs e)
    {
        try
        {
            using var registration = new Registration(AppContext.BaseDirectory);
            registration.Apply(new Dictionary<string, bool> { ["photoshop"] = PhotoshopToggle.IsOn, ["illustrator"] = IllustratorToggle.IsOn, ["indesign"] = InDesignToggle.IsOn, ["premiere"] = PremiereToggle.IsOn, ["aftereffects"] = AfterEffectsToggle.IsOn });
            ApplyButton.IsEnabled = false;
            ShowStatus("Changes applied", "Reopen your folder to see changes. Previously cached thumbnails can remain visible.", InfoBarSeverity.Success);
        }
        catch (Exception error) { ShowStatus("Could not apply changes", error.Message, InfoBarSeverity.Error); }
    }
    private async void OnRemove(object sender, RoutedEventArgs e)
    {
        var dialog = new ContentDialog
        {
            XamlRoot = Root.XamlRoot,
            Title = "Remove CC Thumbnails from Windows?",
            Content = "All thumbnail groups are turned off and previous Windows settings are restored. You can turn groups on again later. After this, close Explorer windows (or sign out) before deleting a portable folder.",
            PrimaryButtonText = "Remove", CloseButtonText = "Cancel",
            DefaultButton = ContentDialogButton.Close
        };
        if (await dialog.ShowAsync() != ContentDialogResult.Primary) return;
        try
        {
            using (var registration = new Registration(AppContext.BaseDirectory)) registration.Uninstall();
            loading = true;
            PhotoshopToggle.IsOn = IllustratorToggle.IsOn = InDesignToggle.IsOn = PremiereToggle.IsOn = AfterEffectsToggle.IsOn = false;
            loading = false;
            ApplyButton.IsEnabled = false;
            ShowStatus("Registrations removed", "CC Thumbnails is no longer registered with Windows. Cached thumbnails can remain until the cache is cleared.", InfoBarSeverity.Success);
        }
        catch (Exception error) { ShowStatus("Could not remove registrations", error.Message, InfoBarSeverity.Error); }
    }
    private void ShowStatus(string title, string message, InfoBarSeverity severity)
    {
        StatusBar.Title = title; StatusBar.Message = message; StatusBar.Severity = severity; StatusBar.IsOpen = true;
    }
    private async void OnTestFile(object sender, RoutedEventArgs e)
    {
        TestButton.IsEnabled = false;
        try
        {
            var picker = new FileOpenPicker();
            WinRT.Interop.InitializeWithWindow.Initialize(picker, WinRT.Interop.WindowNative.GetWindowHandle(this));
            foreach (var extension in new[] { ".psd", ".psb", ".ai", ".indd", ".indt", ".prproj", ".aep", ".aepx", ".aet" }) picker.FileTypeFilter.Add(extension);
            var file = await picker.PickSingleFileAsync();
            if (file is null) return;
            await CheckFileAsync(file.Path);
        }
        catch (Exception error) { TestResult.Text = error.Message; }
        finally { TestButton.IsEnabled = true; }
    }

    public async Task CheckFileAsync(string path)
    {
        string? folder = null;
        TestButton.IsEnabled = false;
        TestImage.Source = null;
        FileInspector.IsExpanded = true;
        try
        {
            if (!new[] { ".psd", ".psb", ".ai", ".indd", ".indt", ".prproj", ".aep", ".aepx", ".aet" }.Contains(Path.GetExtension(path), StringComparer.OrdinalIgnoreCase))
                throw new IOException("Choose a supported Adobe project file.");
            if (!File.Exists(path)) throw new FileNotFoundException("The selected file could not be found.");
            folder = Path.Combine(Path.GetTempPath(), "CCThumbnails-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(folder);
            var output = Path.Combine(folder, "preview.png");
            var start = new ProcessStartInfo(Path.Combine(AppContext.BaseDirectory, "CCThumbnails.Inspect.exe"))
            { UseShellExecute = false, CreateNoWindow = true, RedirectStandardError = true };
            start.ArgumentList.Add(Path.GetFullPath(path)); start.ArgumentList.Add(output);
            TestResult.Text = "Checking preview…";
            var watch = Stopwatch.StartNew();
            using var process = Process.Start(start) ?? throw new IOException("Could not start the preview checker.");
            using var timeout = new CancellationTokenSource(TimeSpan.FromSeconds(12));
            try { await process.WaitForExitAsync(timeout.Token); }
            catch (OperationCanceledException) { process.Kill(true); await process.WaitForExitAsync(); throw new IOException("This file took too long to preview."); }
            if (process.ExitCode != 0)
            {
                TestResult.Text = "No usable preview. Save an embedded preview for Photoshop/InDesign or a PDF-compatible Illustrator file. For Premiere/After Effects, add a PNG or JPEG named after the complete project filename (for example, Project.aep.png).";
                return;
            }
            var image = new BitmapImage();
            var previewFile = await Windows.Storage.StorageFile.GetFileFromPathAsync(output);
            using var data = await previewFile.OpenReadAsync();
            await image.SetSourceAsync(data);
            TestImage.Source = image;
            TestResult.Text = $"{Path.GetFileName(path)} · Preview available · {watch.ElapsedMilliseconds} ms";
        }
        catch (Exception error) { TestResult.Text = error.Message; }
        finally
        {
            if (folder is not null) { try { Directory.Delete(folder, true); } catch (IOException) { } }
            TestButton.IsEnabled = true;
        }
    }
}

