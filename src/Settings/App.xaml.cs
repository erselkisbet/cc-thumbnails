using Microsoft.UI.Xaml;

namespace CCThumbnails.Settings;
public partial class App : Application
{
    private Window? window;
    public App()
    {
        UnhandledException += (_, args) => WriteDiagnostic(new Exception(args.Message, args.Exception));
        if (!string.IsNullOrWhiteSpace(Environment.GetEnvironmentVariable("CC_THUMBNAILS_DIAGNOSTIC_LOG")))
        {
            DebugSettings.IsXamlResourceReferenceTracingEnabled = true;
            DebugSettings.XamlResourceReferenceFailed += (_, args) => File.AppendAllText(Environment.GetEnvironmentVariable("CC_THUMBNAILS_DIAGNOSTIC_LOG")!, args.Message + Environment.NewLine);
        }
        try { InitializeComponent(); }
        catch (Exception error) { WriteDiagnostic(error); throw; }
    }
    protected override async void OnLaunched(LaunchActivatedEventArgs args)
    {
        try
        {
            var main = new MainWindow();
            window = main;
            window.Activate();
            var command = Environment.GetCommandLineArgs();
            if (command.Length == 3 && command[1] == "--check") await main.CheckFileAsync(command[2]);
        }
        catch (Exception error) { WriteDiagnostic(error); throw; }
    }
    private static void WriteDiagnostic(Exception error)
    {
        // Opt-in development diagnostics; normal installations create no log.
        var path = Environment.GetEnvironmentVariable("CC_THUMBNAILS_DIAGNOSTIC_LOG");
        if (!string.IsNullOrWhiteSpace(path)) File.AppendAllText(path, error.ToString() + Environment.NewLine);
    }
}
