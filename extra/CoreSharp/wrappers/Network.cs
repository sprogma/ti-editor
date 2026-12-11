using CoreSharp.Native;
using CoreSharp.Utils;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;

namespace CoreSharp.Wrappers;

public class NetworkNodeStats
{
    public double IdlePower { get; }
    public TimeSpan Ping { get; }
    public long Bandwidth { get; }
    public long FreeRam { get; }
    public long FreeDisk { get; }

    internal NetworkNodeStats(in NetworkStat native)
    {
        IdlePower = native.idle_power;
        Ping = TimeSpan.FromTicks(native.ping / 100);
        Bandwidth = native.bandwidth;
        FreeRam = native.free_ram;
        FreeDisk = native.free_disk;
    }
}

public readonly record struct NetworkNode(ulong Id)
{
    public NetworkNode(long id) : this(unchecked((ulong)id)) { }

    public static NetworkNode Self() => new(CoreNetwork.GetSelfNode());

    // TODO: make this return new peer
    public static void Connect(string ip, ushort port) => CoreNetwork.ConnectDirect(ip, port);

    // public IPEndPoint Address() => new(CoreNetwork.GetAddress(Id));

    public static NetworkNode[] List() => [.. CoreNetwork.ListNodes().Select(x => new NetworkNode(x))];

    public NetworkNodeStats GetStats() => new(CoreNetwork.GetNodeStat(Id));

    public override string ToString() => $"NetworkNode<{Id}>";
}

internal static class CoreNetwork
{
    public static ulong GetSelfNode() => NativeMethods.network_get_self();

    public static ulong[] ListNodes()
    {
        return BufferHelper.ReadArray<ulong>(
            (ptr, cap) => unsafe(NativeMethods.network_list(ptr, cap)));
    }

    public static NetworkStat GetNodeStat(ulong node)
    {
        unsafe
        {
            NetworkStat stat;
            NativeMethods.network_stat(node, &stat);
            return stat;
        }
    }

    public static bool ConnectDirect(string ip, ushort port)
    {
        PeerAddrNative addr = new() { type = PeerAddrType.DirectIp, direct_port = port };
        byte[] ipBytes = Encoding.ASCII.GetBytes(ip);
        int len = Math.Min(ipBytes.Length, 63);
        for (int i = 0; i < len; i++) addr.direct_ip[i] = ipBytes[i];

        return unsafe(NativeMethods.network_open_connection(&addr)) == 0;
    }

    public static long ConnectNat(ulong sessionId, string extIp, ushort extPort, ushort localPort)
    {
        PeerAddrNative addr = new()
        {
            type = PeerAddrType.NatPunch,
            nat_session_id = sessionId,
            nat_ext_port = extPort,
            nat_local_port = localPort
        };
        byte[] ipBytes = Encoding.ASCII.GetBytes(extIp);
        int len = Math.Min(ipBytes.Length, 63);
        for (int i = 0; i < len; i++) addr.nat_ext_ip[i] = ipBytes[i];

        return unsafe(NativeMethods.network_open_connection(&addr));
    }

    public static NativeTaskId[] Run(ulong node, params RequestItem[] requests)
    {
        int count = requests.Length;
        var nativeReqs = new RequestInfoNative[count];
        var destIds = new NativeTaskId[count];

        try
        {
            unsafe
            {
                for (int i = 0; i < count; i++)
                {
                    nativeReqs[i] = new()
                    {
                        request_type = requests[i].RequestType,
                        args_size = requests[i].Args.Size,
                        args_ptr = requests[i].Args.Pointer
                    };
                }

                fixed (RequestInfoNative* reqPtr = nativeReqs)
                fixed (NativeTaskId* destPtr = destIds)
                {
                    NativeMethods.network_run(node, destPtr, reqPtr, count);
                }
            }

            return destIds;
        }
        finally
        {
            for (int i = 0; i < count; i++)
            {
                requests[i].Dispose();
            }
        }
    }

    public static NativeTaskId RunOne(ulong node, RequestItem request)
    {
        try
        {
            unsafe
            {
                NativeTaskId destId;
                RequestInfoNative nativeReq = new()
                {
                    request_type = request.RequestType,
                    args_size = request.Args.Size,
                    args_ptr = request.Args.Pointer
                };

                NativeMethods.network_run(node, &destId, &nativeReq, 1);

                return destId;
            }
        }
        finally
        {
            request.Dispose();
        }
    }

    public static void Quit() => NativeMethods.network_quit();
}

