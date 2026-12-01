// Loaded by the existing Windows simulator. Uses the .NET serial driver shipped with Windows PowerShell.
using System;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.IO.Ports;
using System.Text;
using System.Threading;

namespace ZD8 {
    public sealed class LilygoUsbReplay {
        private readonly CancellationTokenSource stop = new CancellationTokenSource();
        private volatile string status = "Waiting for LILYGO identification...";
        private volatile bool done;
        public string Status { get { return status; } }
        public bool Done { get { return done; } }
        public void Stop() { stop.Cancel(); }

        public static LilygoUsbReplay Start(string portName, string path) {
            var job = new LilygoUsbReplay();
            var thread = new Thread(() => job.SerialRun(portName, path));
            thread.IsBackground = true;
            thread.Start();
            return job;
        }

        private void SerialRun(string portName, string path) {
            try {
                using (var port = new SerialPort(portName, 115200)) {
                    port.DtrEnable = false;
                    port.RtsEnable = false;
                    port.WriteTimeout = 1200;
                    port.ReadTimeout = 100;
                    port.NewLine = "\n";
                    port.Open();
                    var input = new BoardLines(port);
                    Transfer(path, input.Next, port.WriteLine, true, stop.Token, message => status = message);
                }
            } catch (OperationCanceledException) {
                status = "Stopped. The last USB readings will expire on the display.";
            } catch (Exception error) {
                status = "Replay stopped: " + error.Message;
            } finally {
                done = true;
            }
        }

        private sealed class BoardLines {
            private readonly SerialPort port;
            private readonly StringBuilder line = new StringBuilder(550);
            private readonly byte[] buffer = new byte[512];
            private int position, length;
            private bool discard;
            internal BoardLines(SerialPort port) { this.port = port; }
            internal string Next() {
                try {
                    for (int i = 0; i < 600; ++i) {
                        if (position == length) {
                            length = port.Read(buffer, 0, buffer.Length);
                            position = 0;
                            if (length == 0) return null;
                        }
                        int b = buffer[position++];
                        if (b == 10) {
                            string result = discard ? "" : line.ToString().TrimEnd('\r');
                            line.Length = 0;
                            discard = false;
                            return result;
                        }
                        if (line.Length == 550) discard = true;
                        if (!discard) line.Append((char)b);
                    }
                } catch (TimeoutException) { }
                return null;
            }
        }

        // Return only complete SD records. A recording interrupted during a write can end mid-line.
        private static string Record(TextReader file, char[] buffer) {
            int n = 0, c;
            while ((c = file.Read()) >= 0) {
                if (c == '\n') return new string(buffer, 0, n > 0 && buffer[n-1] == '\r' ? n-1 : n);
                if (n == buffer.Length) throw new InvalidDataException("Oversize SD record.");
                buffer[n++] = (char)c;
            }
            return null;
        }

        private static void AwaitReply(Func<string> read, string expected, CancellationToken stop) {
            var timeout = Stopwatch.StartNew();
            while (timeout.ElapsedMilliseconds < 5000) {
                stop.ThrowIfCancellationRequested();
                string line = read();
                if (line == null) continue;
                if (expected == null) {
                    if (line.StartsWith("R boot=", StringComparison.Ordinal)
                        && line.Contains(" board=LILYGO_REMOTE replay=1 ")) return;
                    continue;
                }
                if (line == expected) return;
                // A stop or unplug can leave a partial line or an old acknowledgement.
                if (expected == "ZD8R READY") continue;
                if (line.StartsWith("ZD8R ", StringComparison.Ordinal))
                    throw new IOException("LILYGO rejected the stream or its packet/frame counts differ.");
            }
            throw new IOException(expected == null
                ? "No LILYGO replay firmware identified. Check the selected port, sketch and Serial Monitor."
                : "USB timed out waiting for " + expected + ". Check USB and restart replay.");
        }

        // The host test runs this same sender against the firmware decoder over process pipes.
        public static void Transfer(string path, Func<string> read, Action<string> send, bool paced,
                                    CancellationToken stop, Action<string> progress) {
            using (var file = new StreamReader(path, Encoding.ASCII, false, 32768)) {
                var buffer = new char[550];
                string header = Record(file, buffer);
                if (header == null || !(header.StartsWith("ZD8REC,1,") || header.StartsWith("ZD8REC,2,")))
                    throw new InvalidDataException("Select an original Waveshare .ZD8 recording.");
                string start = Record(file, buffer);
                string[] fields = start == null ? new string[0] : start.Split(',');
                if (fields.Length < 3 || fields[0] != "START" || (fields[2] != "vehicle" && fields[2] != "simulator"))
                    throw new InvalidDataException("Recording has no recognized START record.");
                AwaitReply(read, null, stop); // Nothing is sent to an unidentified port.
                send(""); // Terminate a partial USB line left by an interrupted previous run.
                send("ZD8R BEGIN");
                AwaitReply(read, "ZD8R READY", stop);
                int packets = 0, frames = 0;
                long first = -1, last = -1, maxLag = 0, transportDelay = 0;
                bool closed = false, cleanFile = false;
                var clock = new Stopwatch();
                try {
                    string row;
                    while ((row = Record(file, buffer)) != null) {
                        stop.ThrowIfCancellationRequested();
                        if (row.StartsWith("STOP,")) { cleanFile = true; break; }
                        if (row.StartsWith("H,") || row.StartsWith("I,") || row.StartsWith("E,")) continue;
                        if (!row.StartsWith("P,")) throw new InvalidDataException("Unknown SD record.");
                        int comma = row.IndexOf(',', 2);
                        long us;
                        if (comma < 3 ||
                            !long.TryParse(row.Substring(2, comma-2), NumberStyles.None, CultureInfo.InvariantCulture, out us) ||
                            us < last) throw new InvalidDataException("Invalid packet row or recording clock.");
                        string hex = row.Substring(comma+1);
                        int count;
                        if (hex.Length < 136 || hex.Length > 496 ||
                            !int.TryParse(hex.Substring(12,2), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out count) ||
                            count > 9 || hex.Length != 136 + 40 * count)
                            throw new InvalidDataException("Invalid recorded packet length.");
                        if (first < 0) { first = us; clock.Start(); }
                        last = us;
                        long target = us-first;
                        if (paced) {
                            long deadline = target + transportDelay;
                            while (clock.Elapsed.Ticks/10 < deadline) {
                                stop.ThrowIfCancellationRequested();
                                Thread.Sleep(1);
                            }
                            long late = clock.Elapsed.Ticks/10 - deadline;
                            maxLag = Math.Max(late/1000,maxLag);
                            // Resume at this point after USB backpressure. Each recorded packet
                            // still carries its original time and must be confirmed by the board.
                            if (late > 100000) transportDelay += late;
                        }
                        send("P," + target.ToString(CultureInfo.InvariantCulture) + "," + hex);
                        ++packets;
                        frames += count;
                        if (packets % 8 == 0) {
                            send("ZD8R SYNC");
                            AwaitReply(read,"ZD8R ACK " + packets + " " + frames,stop);
                            if (packets % 128 == 0)
                                progress(String.Format("Playing {0:F1} s   |   {1:N0} frames confirmed   |   USB delay {2:F1} s",target/1e6,frames,transportDelay/1e6));
                        }
                    }
                    if (packets == 0) throw new InvalidDataException("Recording contains no complete packets.");
                    send("ZD8R END");
                    AwaitReply(read,"ZD8R DONE " + packets + " " + frames,stop);
                    closed = true;
                    progress(String.Format("{0}   |   {1:N0} packets / {2:N0} frames confirmed   |   {3:F1} s recorded in {4:F1} s   |   max send lag {5} ms",
                        cleanFile ? "Complete" : "End of interrupted recording", packets, frames,
                        (last-first)/1e6, clock.Elapsed.TotalSeconds, maxLag));
                } finally {
                    if (!closed) { try { send("ZD8R END"); } catch (IOException) { } catch (InvalidOperationException) { } catch (TimeoutException) { } }
                }
            }
        }
    }
}
