using CCThumbnails.Core;

try
{
    using var registration = new Registration(AppContext.BaseDirectory);
    switch (args.FirstOrDefault())
    {
        case "install": registration.Install(); break;
        case "uninstall": registration.Uninstall(); break;
        case "status":
            foreach (var group in new[] { "photoshop", "illustrator", "indesign", "premiere", "aftereffects" })
                Console.WriteLine($"{group}: {registration.IsEnabled(group)}");
            break;
        default: Console.Error.WriteLine("Usage: CCThumbnails.Register.exe install|uninstall|status"); return 2;
    }
    return 0;
}
catch (Exception error) { Console.Error.WriteLine(error.Message); return 1; }
