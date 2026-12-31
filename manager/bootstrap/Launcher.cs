using System;
using System.IO;
using System.Diagnostics;
using System.Windows.Forms;
class Launcher {
 [STAThread] static void Main() {
  try {
   string root=AppDomain.CurrentDomain.BaseDirectory;
   string ps=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System), @"WindowsPowerShell\v1.0\powershell.exe");
   bool play=Path.GetFileNameWithoutExtension(Application.ExecutablePath).StartsWith("Play-",StringComparison.OrdinalIgnoreCase);
   Process.Start(new ProcessStartInfo(ps,"-NoProfile -ExecutionPolicy Bypass -File \""+Path.Combine(root,"Launcher.ps1")+"\""+(play?" -Play":"")){UseShellExecute=false,CreateNoWindow=true,WorkingDirectory=root});
  } catch(Exception e){MessageBox.Show(e.Message,"Night Relay");}
 }
}
