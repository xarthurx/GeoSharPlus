#nullable enable
// GeoSharPlus core: the trace file that names the native call in progress.
using System;
using System.Globalization;
using System.IO;
using System.Text;

namespace Gsp;

// A file with one line: the call that is in progress. If native code stops the process, the
// file names the call that did it.
internal sealed class CallTrace : IDisposable {
  private readonly FileStream _stream;
  private readonly string _checkName;

  // Creates the file, or makes an existing file empty. Other processes can read the file
  // and delete it while it is open.
  public CallTrace(string path, string checkName) {
    ArgumentNullException.ThrowIfNull(path);
    ArgumentNullException.ThrowIfNull(checkName);
    string fullPath = Path.GetFullPath(path);
    if (Path.GetDirectoryName(fullPath) is { Length: > 0 } folder) {
      Directory.CreateDirectory(folder);
    }
    _stream = new FileStream(fullPath, FileMode.Create, FileAccess.Write,
                             FileShare.ReadWrite | FileShare.Delete);
    _checkName = checkName;
  }

  // Replaces the content of the file with the line for the call that starts now.
  public void BeforeCall(string function, string caseFile, string change) =>
      Replace($"call in progress: function {function}, case file {caseFile}, changed input: {change}");

  // Replaces the content of the file with the line for a check that ended normally.
  public void Finished() => Replace("the check finished. No call is in progress.");

  public void Dispose() => _stream.Dispose();

  // Writes the line and gives it to the operating system. The line then survives a stop of
  // this process.
  private void Replace(string text) {
    string time = DateTime.UtcNow.ToString("O", CultureInfo.InvariantCulture);
    string processId = Environment.ProcessId.ToString(CultureInfo.InvariantCulture);
    byte[] bytes = Encoding.UTF8.GetBytes($"{time} pid {processId} {_checkName}: {text}\n");
    _stream.SetLength(0);
    _stream.Position = 0;
    _stream.Write(bytes, 0, bytes.Length);
    _stream.Flush();
  }
}
