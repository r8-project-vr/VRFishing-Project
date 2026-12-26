using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Diagnostics;
using System.Collections.Generic;
using System.Runtime.InteropServices.WindowsRuntime;
using Windows.Devices.Bluetooth;
using Windows.Devices.Bluetooth.Advertisement;
using Windows.Devices.Bluetooth.GenericAttributeProfile;
using Windows.Devices.Enumeration;
using Windows.Storage.Streams;

using Mode = Windows.Devices.Bluetooth.GenericAttributeProfile.GattClientCharacteristicConfigurationDescriptorValue;
using Status = Windows.Devices.Bluetooth.GenericAttributeProfile.GattCommunicationStatus;

internal static class Reader
{
    static readonly Guid ServiceId = new Guid("682a0468-1482-63be-dc47-4296d65ad4b8");
    static readonly string[] Fields = { "D4B9", "D4BA", "D4BB", "D4BD" };
    static readonly object Output = new object();
    static readonly CancellationTokenSource Stop = new CancellationTokenSource();
    static StreamWriter Csv, Log;
    static bool Finished;
    const BluetoothCacheMode Live = BluetoothCacheMode.Uncached;

    static void Print(string text)
    {
        lock (Output)
        {
            if (Finished) return;
            string line = DateTime.Now.ToString("HH:mm:ss.fff") + "  " + text;
            Console.WriteLine(line);
            Log.WriteLine(line);
        }
    }

    static async Task<T> Wait<T>(Windows.Foundation.IAsyncOperation<T> operation)
    {
        using (var timeout = new CancellationTokenSource())
        {
            var work = operation.AsTask();
            if (await Task.WhenAny(work, Task.Delay(12000, timeout.Token)) != work)
            {
                operation.Cancel();
                throw new TimeoutException("蓝牙请求超时");
            }
            timeout.Cancel();
            return await work;
        }
    }

    sealed class Channel
    {
        public GattCharacteristic Target;
        public string Id;
        public Mode? Restore;
        public bool Listening;
        public bool Active = true;
        public int Reads, Notices, ValidReads, ValidNotices;
        public string LastRead, LastNotice;
        public string Device;

        public void Receive(GattCharacteristic sender, GattValueChangedEventArgs e)
        {
            try { Record(e.CharacteristicValue, true, e.Timestamp); }
            catch (Exception ex) { Print(Device + " 通知异常 " + ex.Message); }
        }

        public void Record(IBuffer buffer, bool notify, DateTimeOffset stamp)
        {
            byte[] data = buffer.Length == 0 ? new byte[0] : buffer.ToArray();
            string hex = BitConverter.ToString(data);
            bool valid = Id == "D4BD" ? data.Length == 1 && data[0] < 4 : data.Length > 0;
            string source = notify ? "NOTIFY" : "READ";
            lock (Output)
            {
                if (!Active || Finished) return;
                bool changed = LastRead != hex;
                if (notify)
                {
                    Notices++;
                    if (valid) ValidNotices++;
                    LastNotice = hex;
                }
                else
                {
                    Reads++;
                    if (valid) ValidReads++;
                    LastRead = hex;
                }
                Csv.WriteLine("{0:O},{1},{2},{3},{4},{5},{6}", stamp.ToLocalTime(), Device,
                    Id, source, notify ? Notices : Reads, data.Length, hex);
                if (notify || changed)
                    Print(Device + "  " + Id + "  " + source + "  " +
                          (data.Length == 0 ? "空 (0 字节)" : hex) +
                          (Id == "D4BD" && data.Length > 0 && !valid ? "  格式待确认" : ""));
            }
        }

        async Task<Mode?> GetMode()
        {
            var before = await Wait(Target.ReadClientCharacteristicConfigurationDescriptorAsync());
            if (before.Status == Status.Success) return before.ClientCharacteristicConfigurationDescriptor;
            Print(Device + " " + Id + " 系统通知配置查询 " + before.Status + "，核对 2902 描述符");
            var desc = await Wait(Target.GetDescriptorsForUuidAsync(
                new Guid("00002902-0000-1000-8000-00805f9b34fb"), Live));
            if (desc.Status == Status.Success && desc.Descriptors.Count == 1)
            {
                var value = await Wait(desc.Descriptors[0].ReadValueAsync(Live));
                if (value.Status == Status.Success && value.Value.Length == 2)
                    return (Mode)BitConverter.ToUInt16(value.Value.ToArray(), 0);
                Print(Device + " " + Id + " 描述符读取 " + value.Status + " " + value.ProtocolError);
            }
            else Print(Device + " " + Id + " 描述符发现 " + desc.Status);
            return null;
        }

        public async Task Subscribe()
        {
            var mode = await GetMode();
            if (!mode.HasValue)
            {
                Print(Device + " " + Id + " 通知设置未知，只读取");
                return;
            }
            if (mode != Mode.None && mode != Mode.Notify)
            {
                Print(Device + " " + Id + " 保留原设置 " + mode);
                return;
            }
            Target.ValueChanged += Receive;
            Listening = true;
            if (mode == Mode.None)
            {
                Restore = mode;
                var status = await Wait(Target.WriteClientCharacteristicConfigurationDescriptorAsync(Mode.Notify));
                if (status != Status.Success)
                {
                    Print(Device + " " + Id + " 订阅失败 " + status);
                    return;
                }
            }
            Print(Device + " " + Id + " 已订阅（原设置 " + mode + "）");
        }

        public async Task Close()
        {
            try
            {
                if (Restore.HasValue)
                {
                    var state = await Wait(Target.WriteClientCharacteristicConfigurationDescriptorAsync(Restore.Value));
                    var check = await GetMode();
                    bool ok = state == Status.Success && check == Restore;
                    Print(Device + " " + Id + (ok ? " 已恢复并核对通知设置" :
                          " 恢复未确认 " + state + "/" + check));
                }
            }
            catch (Exception ex) { Print(Device + " " + Id + " 恢复未确认 " + ex.Message); }
            finally
            {
                lock (Output) Active = false;
                if (Listening) Target.ValueChanged -= Receive;
            }
        }
    }

    static async Task<BluetoothLEDevice> Find(string suffix, bool scan)
    {
        var devices = new Dictionary<string, DeviceInformation>(StringComparer.OrdinalIgnoreCase);
        foreach (string query in new[] { BluetoothLEDevice.GetDeviceSelectorFromPairingState(true),
                  BluetoothLEDevice.GetDeviceSelectorFromConnectionStatus(BluetoothConnectionStatus.Connected) })
        {
            foreach (var item in await Wait(DeviceInformation.FindAllAsync(query)))
                if (item.Name == "BicycleDevice" && item.Id.EndsWith(suffix, StringComparison.OrdinalIgnoreCase))
                    devices[item.Id] = item;
        }
        if (devices.Count > 1) throw new InvalidOperationException("地址尾号冲突，已拒绝连接");
        if (devices.Count == 1 && !scan)
            return await Wait(BluetoothLEDevice.FromIdAsync(devices.Values.First().Id));
        string tail = suffix.Replace(":", "");
        var hit = new TaskCompletionSource<BluetoothLEAdvertisementReceivedEventArgs>();
        var watcher = new BluetoothLEAdvertisementWatcher { ScanningMode = BluetoothLEScanningMode.Active };
        watcher.Received += (sender, e) =>
        {
            if (e.BluetoothAddress.ToString("X12").EndsWith(tail) &&
                (e.Advertisement.ServiceUuids.Contains(ServiceId) || e.Advertisement.LocalName == "BicycleDevice"))
                hit.TrySetResult(e);
        };
        Print(suffix + " 搜索实时广播");
        watcher.Start();
        try
        {
            var timer = Task.Delay(6000, Stop.Token);
            await Task.WhenAny(hit.Task, timer);
            Stop.Token.ThrowIfCancellationRequested();
            if (!hit.Task.IsCompleted) throw new IOException("没有收到匹配广播 " + watcher.Status);
        }
        finally { watcher.Stop(); }
        var packet = await hit.Task;
        Print(suffix + " 实时广播 " + packet.RawSignalStrengthInDBm + " dBm  D4B8=" +
              packet.Advertisement.ServiceUuids.Contains(ServiceId) + "  " + packet.BluetoothAddressType);
        return await Wait(BluetoothLEDevice.FromBluetoothAddressAsync(packet.BluetoothAddress, packet.BluetoothAddressType));
    }

    static async Task Capture(string suffix, List<Channel> channels, bool scan)
    {
        using (var device = await Find(suffix, scan))
        {
            if (device == null) throw new InvalidOperationException("无访问权限或设备不可用");
            if (!device.BluetoothAddress.ToString("X12").EndsWith(suffix.Replace(":", "")))
                throw new InvalidOperationException("地址不一致");
            Print(suffix + " " + device.Name + " 系统连接 " + device.ConnectionStatus);
            var result = await Wait(device.GetGattServicesAsync(Live));
            Exception failure = null;
            try
            {
                if (result.Status != Status.Success)
                    throw new IOException("服务发现 " + result.Status + "，系统连接 " + device.ConnectionStatus);
                var service = result.Services.SingleOrDefault(x => x.Uuid == ServiceId);
                if (service == null) throw new IOException("缺少 D4B8 服务");
                var chars = await Wait(service.GetCharacteristicsAsync(Live));
                if (chars.Status != Status.Success) throw new IOException("特征枚举 " + chars.Status);
                foreach (string field in Fields)
                {
                    Guid id = new Guid(ServiceId.ToString().Substring(0, 32) + field);
                    var c = chars.Characteristics.SingleOrDefault(x => x.Uuid == id);
                    if (c == null || !c.CharacteristicProperties.HasFlag(GattCharacteristicProperties.Read)) continue;
                    var channel = new Channel { Device = suffix, Id = field, Target = c };
                    channels.Add(channel);
                    if (c.CharacteristicProperties.HasFlag(GattCharacteristicProperties.Notify))
                    {
                        try { await channel.Subscribe(); }
                        catch (Exception ex) { Print(suffix + " " + field + " 订阅异常 " + ex.Message); }
                    }
                }
                if (channels.Count == 0) throw new IOException("找不到可读的目标特征");
                Print(suffix + " 开始采集 D4B8  |  READ 主动读取  NOTIFY 设备通知");
                var clock = Stopwatch.StartNew();
                int errors = 0;
                while (!Stop.IsCancellationRequested)
                {
                    bool success = false;
                    foreach (var c in channels)
                    {
                        if (Stop.IsCancellationRequested) break;
                        var read = await Wait(c.Target.ReadValueAsync(Live));
                        if (read.Status == Status.Success)
                        {
                            c.Record(read.Value, false, DateTimeOffset.Now);
                            success = true;
                        }
                        else if (errors == 0) Print(suffix + " " + c.Id + " 读取失败 " + read.Status);
                    }
                    errors = success ? 0 : errors + 1;
                    if (errors >= 2 || device.ConnectionStatus == BluetoothConnectionStatus.Disconnected)
                        throw new IOException("链路已断开或连续读取失败");
                    if (clock.ElapsedMilliseconds >= 4000)
                    {
                        Summary(suffix, channels, "采集中");
                        clock.Restart();
                    }
                    await Task.Delay(380, Stop.Token);
                }
            }
            catch (Exception ex) { failure = ex; }
            foreach (var c in channels)
            {
                try { await c.Close(); }
                catch (Exception ex) { Print(suffix + " 清理异常 " + ex.Message); }
            }
            foreach (var s in result.Services) s.Dispose();
            if (failure != null) System.Runtime.ExceptionServices.ExceptionDispatchInfo.Capture(failure).Throw();
        }
    }

    static void Summary(string suffix, List<Channel> rows, string label)
    {
        lock (Output)
        {
            Print(suffix + " " + label + " 读取/通知  " + string.Join("  ", rows.Select(c =>
                c.Id + " " + c.Reads + "/" + c.Notices +
                (c.Id == "D4BD" ? " 末次读=" + (c.LastRead ?? "-") + " 末次通知=" + (c.LastNotice ?? "-") : ""))));
        }
    }

    static async Task<bool> Run(string suffix, bool scan)
    {
        int goodReads = 0, goodNotices = 0;
        while (!Stop.IsCancellationRequested)
        {
            var channels = new List<Channel>();
            try { await Capture(suffix, channels, scan); }
            catch (OperationCanceledException) { if (!Stop.IsCancellationRequested) Print(suffix + " 操作取消"); }
            catch (Exception ex) { Print(suffix + " " + ex.Message + " 0x" + ex.HResult.ToString("X8")); }
            if (channels.Count > 0)
            {
                Summary(suffix, channels, "本次会话");
                foreach (var c in channels.Where(x => suffix != "34:4A" || x.Id == "D4BD"))
                {
                    goodReads += c.ValidReads;
                    goodNotices += c.ValidNotices;
                }
            }
            if (Stop.IsCancellationRequested) break;
            scan = !scan;
            Print(suffix + " 等待 3 秒重试，请保持模块供电并断开手机连接");
            try { await Task.Delay(3000, Stop.Token); } catch (OperationCanceledException) { break; }
        }
        Print(suffix + " 非空且格式匹配的读取 " + goodReads + "，通知 " + goodNotices);
        return goodReads > 0 || goodNotices > 0;
    }

    [MTAThread]
    static int Main(string[] args)
    {
        Console.OutputEncoding = new UTF8Encoding(false);
        string[] targets = { "34:4A" };
        int seconds = 0;
        bool scan = false;
        for (int i = 0; i < args.Length; ++i)
        {
            if (args[i] == "--both") targets = new[] { "34:4A", "8F:02" };
            else if (args[i] == "--hand") targets = new[] { "8F:02" };
            else if (args[i] == "--foot") targets = new[] { "34:4A" };
            else if (args[i] == "--scan") scan = true;
            else if (args[i] == "--seconds" && i + 1 < args.Length &&
                     int.TryParse(args[++i], out seconds) && seconds > 0 && seconds <= 86400) {}
            else
            {
                Console.WriteLine("BleRawReader.exe [--foot | --hand | --both] [--scan] [--seconds 1..86400]");
                return 2;
            }
        }
        string root = Path.GetFullPath(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, @"..\..\..\Saved\BleRawReader"));
        Directory.CreateDirectory(root);
        string path = Path.Combine(root, DateTime.Now.ToString("yyyyMMdd-HHmmss-fff") + "-" + Process.GetCurrentProcess().Id);
        using (Log = new StreamWriter(path + ".log", false, Encoding.UTF8))
        using (Csv = new StreamWriter(path + ".csv", false, Encoding.UTF8))
        {
            Log.AutoFlush = Csv.AutoFlush = true;
            Csv.WriteLine("local_time,device_tail,characteristic,source,sequence,bytes,hex");
            Console.CancelKeyPress += delegate(object o, ConsoleCancelEventArgs e) { e.Cancel = true; Stop.Cancel(); };
            Print("蓝牙原始读取  " + string.Join(" + ", targets) + "   按 Q 或 Ctrl+C 停止并恢复通知");
            Print("保存到 " + path + ".csv");
            if (seconds > 0) Stop.CancelAfter(TimeSpan.FromSeconds(seconds));
            var all = Task.WhenAll(targets.Select(tail => Task.Run(() => Run(tail, scan))));
            while (!all.Wait(150))
            {
                if (!Console.IsInputRedirected && Console.KeyAvailable && Console.ReadKey(true).Key == ConsoleKey.Q)
                    Stop.Cancel();
            }
            lock (Output) Finished = true;
            return all.Result.All(ok => ok) ? 0 : 1;
        }
    }
}
