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
        private long seekUs = -1, positionUs;
        public string Status { get { return status; } }
        public bool Done { get { return done; } }
        public void Stop() { stop.Cancel(); }
        // Seek: microseconds from the first packet of the file. The newest request wins.
        public void Seek(long us) { Interlocked.Exchange(ref seekUs, Math.Max(0, us)); }
        public long PositionUs { get { return Interlocked.Read(ref positionUs); } }
        private long TakeSeek() { return Interlocked.Exchange(ref seekUs, -1); }

        public static LilygoUsbReplay Start(string portName, string path) { return Start(portName, path, 0); }
        public static LilygoUsbReplay Start(string portName, string path, long fromUs) {
            var job = new LilygoUsbReplay();
            if (fromUs > 0) job.Seek(fromUs);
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
                    Transfer(path, input.Next, port.WriteLine, true, stop.Token, message => status = message,
                             TakeSeek, us => Interlocked.Exchange(ref positionUs, us));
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

        // Reads an original SD recording: header and START checked, then packet rows with their
        // microsecond clock and hex packet. H, I and E rows are skipped; STOP marks a clean end.
        private sealed class Packets : IDisposable {
            private readonly StreamReader file;
            private readonly char[] buffer = new char[550];
            private long last = -1;
            internal long First = -1;
            internal bool Clean;
            internal Packets(string path) {
                file = new StreamReader(path, Encoding.ASCII, false, 32768);
                string header = Record();
                if (header == null || !(header.StartsWith("ZD8REC,1,") || header.StartsWith("ZD8REC,2,")))
                    throw new InvalidDataException("Select an original Waveshare .ZD8 recording.");
                string start = Record();
                string[] fields = start == null ? new string[0] : start.Split(',');
                if (fields.Length < 3 || fields[0] != "START" || (fields[2] != "vehicle" && fields[2] != "simulator"))
                    throw new InvalidDataException("Recording has no recognized START record.");
            }
            public void Dispose() { file.Dispose(); }
            // Return only complete SD records. A recording interrupted during a write can end mid-line.
            private string Record() {
                int n = 0, c;
                while ((c = file.Read()) >= 0) {
                    if (c == '\n') return new string(buffer, 0, n > 0 && buffer[n-1] == '\r' ? n-1 : n);
                    if (n == buffer.Length) throw new InvalidDataException("Oversize SD record.");
                    buffer[n++] = (char)c;
                }
                return null;
            }
            // rel: microseconds since the first packet of the file.
            internal bool Next(out long rel, out string hex, out int count) {
                rel = 0; hex = null; count = 0;
                if (Clean) return false;
                string row;
                while ((row = Record()) != null) {
                    if (row.StartsWith("STOP,")) { Clean = true; return false; }
                    if (row.StartsWith("H,") || row.StartsWith("I,") || row.StartsWith("E,")) continue;
                    if (!row.StartsWith("P,")) throw new InvalidDataException("Unknown SD record.");
                    int comma = row.IndexOf(',', 2);
                    long us;
                    if (comma < 3 ||
                        !long.TryParse(row.Substring(2, comma-2), NumberStyles.None, CultureInfo.InvariantCulture, out us) ||
                        us < last) throw new InvalidDataException("Invalid packet row or recording clock.");
                    hex = row.Substring(comma+1);
                    if (hex.Length < 136 || hex.Length > 496 ||
                        !int.TryParse(hex.Substring(12,2), NumberStyles.HexNumber, CultureInfo.InvariantCulture, out count) ||
                        count > 9 || hex.Length != 136 + 40 * count)
                        throw new InvalidDataException("Invalid recorded packet length.");
                    if (First < 0) First = us;
                    last = us;
                    rel = us - First;
                    return true;
                }
                return false;
            }
        }

        private static int HexByte(string hex, int at) {
            return int.Parse(hex.Substring(at*2, 2), NumberStyles.HexNumber, CultureInfo.InvariantCulture);
        }

        // Length and gear changes of a recording, for the playback slider. Gear is the display's own
        // rule for ID 0x241 (byte 4, bits 3-5, 1-6 valid); a change from one valid gear to another is a shift.
        // Still an unvalidated candidate signal: the marks are a convenience for seeking only.
        public sealed class Overview {
            public long DurationUs;
            public long[] ShiftsUs;
            public int Packets;
        }
        // Background scan for the window, so a large recording does not freeze it.
        public sealed class ScanJob {
            private readonly CancellationTokenSource stop = new CancellationTokenSource();
            private volatile bool done;
            public volatile Overview Result;
            public volatile string Error;
            public bool Done { get { return done; } }
            public void Cancel() { stop.Cancel(); }
            public static ScanJob Start(string path) {
                var job = new ScanJob();
                var thread = new Thread(() => {
                    try { job.Result = Scan(path, job.stop.Token); }
                    catch (OperationCanceledException) { job.Error = "cancelled"; }
                    catch (Exception error) { job.Error = error.Message; }
                    finally { job.done = true; }
                });
                thread.IsBackground = true;
                thread.Start();
                return job;
            }
        }
        public static Overview Scan(string path, CancellationToken stop) {
            var shifts = new System.Collections.Generic.List<long>();
            var result = new Overview();
            using (var packets = new Packets(path)) {
                long rel; string hex; int count, gear = 0;
                while (packets.Next(out rel, out hex, out count)) {
                    if ((++result.Packets & 1023) == 0) stop.ThrowIfCancellationRequested();
                    result.DurationUs = rel;
                    for (int i = 0; i < count; ++i) {
                        int at = 64 + 20*i;   // frame: time(4) id(4) dlc flags data[8] pad(2)
                        if (hex[at*2+8] != '4' || hex[at*2+9] != '1' || hex[at*2+10] != '0' || hex[at*2+11] != '2' ||
                            hex.Substring(at*2+12, 4) != "0000" || HexByte(hex, at+8) != 8 || HexByte(hex, at+9) != 0) continue;
                        int g = (HexByte(hex, at+10+4) >> 3) & 7;
                        if (g < 1 || g > 6) continue;
                        if (gear != 0 && g != gear) shifts.Add(rel);
                        gear = g;
                    }
                }
            }
            if (result.Packets == 0) throw new InvalidDataException("Recording contains no complete packets.");
            result.ShiftsUs = shifts.ToArray();
            return result;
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
            Transfer(path, read, send, paced, stop, progress, null, null);
        }

        // A seek closes the display session (END, confirmed counts) and opens a fresh one (BEGIN) at the
        // new point, because the display only accepts packet times that follow its own clock. BEGIN and
        // the first packet go in one write so the display never draws an empty session between them.
        public static void Transfer(string path, Func<string> read, Action<string> send, bool paced,
                                    CancellationToken stop, Action<string> progress,
                                    Func<long> takeSeek, Action<long> position) {
            Packets file = new Packets(path);
            try {
                AwaitReply(read, null, stop); // Nothing is sent to an unidentified port.
                send(""); // Terminate a partial USB line left by an interrupted previous run.
                long target = takeSeek == null ? -1 : takeSeek();
                if (target < 0) target = 0;
                long requested = target;
                int packets = 0, frames = 0, totalPackets = 0, totalFrames = 0, seeks = 0;
                long maxLag = 0, transportDelay = 0, base_ = 0, rel = 0, readPos = -1, last = -1;
                string hex = null; int count = 0;
                bool open = false, have = false, reposition = true;
                var clock = new Stopwatch();
                try {
                    while (true) {
                        stop.ThrowIfCancellationRequested();
                        if (reposition) {
                            // Back to the start of the file when the target is behind what was read.
                            reposition = false;
                            if (readPos >= 0 && target < readPos) { file.Dispose(); file = new Packets(path); have = false; readPos = -1; }
                            while (!have || rel < target) {
                                have = file.Next(out rel, out hex, out count);
                                if (!have) break;
                                readPos = rel;
                            }
                        } else if (!have) {
                            have = file.Next(out rel, out hex, out count);
                            if (have) readPos = rel;
                        }
                        if (!have) break;
                        if (!open) {
                            base_ = rel;
                            send("ZD8R BEGIN\nP,0," + hex);
                            AwaitReply(read, "ZD8R READY", stop);
                            open = true; packets = frames = 0; transportDelay = 0;
                            clock.Restart();
                        } else {
                            if (paced) {
                                long deadline = rel - base_ + transportDelay;
                                long s = -1;
                                while (clock.Elapsed.Ticks/10 < deadline) {
                                    stop.ThrowIfCancellationRequested();
                                    if (takeSeek != null && (s = takeSeek()) >= 0) break;
                                    Thread.Sleep(1);
                                }
                                if (s >= 0) {
                                    CloseSession(read, send, stop, packets, frames);
                                    open = false; ++seeks; target = s; reposition = true;
                                    continue;
                                }
                                long late = clock.Elapsed.Ticks/10 - deadline;
                                maxLag = Math.Max(late/1000,maxLag);
                                // Resume at this point after USB backpressure. Each recorded packet
                                // still carries its original time and must be confirmed by the board.
                                if (late > 100000) transportDelay += late;
                            }
                            send("P," + (rel - base_).ToString(CultureInfo.InvariantCulture) + "," + hex);
                        }
                        have = false;
                        ++packets; frames += count; ++totalPackets; totalFrames += count;
                        last = rel;
                        if (position != null) position(rel);
                        if (packets % 8 == 0) {
                            send("ZD8R SYNC");
                            AwaitReply(read,"ZD8R ACK " + packets + " " + frames,stop);
                            if (packets % 128 == 0)
                                progress(String.Format("Playing {0:F1} s   |   {1:N0} frames confirmed   |   USB delay {2:F1} s",rel/1e6,totalFrames,transportDelay/1e6));
                        }
                        if (takeSeek != null) {
                            long s = takeSeek();
                            if (s >= 0) {
                                CloseSession(read, send, stop, packets, frames);
                                open = false; ++seeks; target = s; reposition = true;
                            }
                        }
                    }
                    if (totalPackets == 0 && seeks == 0 && requested == 0) throw new InvalidDataException("Recording contains no complete packets.");
                    if (open) { CloseSession(read, send, stop, packets, frames); open = false; }
                    progress(String.Format("{0}   |   {1:N0} packets / {2:N0} frames confirmed   |   {3:F1} s recorded in {4:F1} s   |   max send lag {5} ms{6}",
                        file.Clean ? "Complete" : "End of interrupted recording", totalPackets, totalFrames,
                        Math.Max(0, last)/1e6, clock.Elapsed.TotalSeconds, maxLag,
                        seeks > 0 ? "   |   " + seeks + " seek(s), counts per session confirmed" : ""));
                } finally {
                    if (open) { try { send("ZD8R END"); } catch (IOException) { } catch (InvalidOperationException) { } catch (TimeoutException) { } }
                }
            } finally {
                file.Dispose();
            }
        }

        private static void CloseSession(Func<string> read, Action<string> send, CancellationToken stop, int packets, int frames) {
            send("ZD8R END");
            AwaitReply(read, "ZD8R DONE " + packets + " " + frames, stop);
        }
    }
}
