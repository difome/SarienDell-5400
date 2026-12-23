using System;
using System.Text;
using System.Runtime.InteropServices;
using System.ComponentModel;

namespace Sarien {
    // Called only when the Sarien root is absent and the driver is staged.
    public static class KeyboardRoot {
        [StructLayout(LayoutKind.Sequential)]
        struct Info { public uint size; public Guid type; public uint devInst; public IntPtr reserved; }
        [DllImport("setupapi.dll", SetLastError=true)]
        static extern IntPtr SetupDiCreateDeviceInfoList(ref Guid type, IntPtr hwnd);
        [DllImport("setupapi.dll", SetLastError=true, CharSet=CharSet.Unicode)]
        static extern bool SetupDiCreateDeviceInfo(IntPtr list, string name, ref Guid type,
            string desc, IntPtr hwnd, uint flags, ref Info info);
        [DllImport("setupapi.dll", SetLastError=true, CharSet=CharSet.Unicode)]
        static extern bool SetupDiSetDeviceRegistryProperty(IntPtr list, ref Info info,
            uint prop, byte[] data, uint length);
        [DllImport("setupapi.dll", SetLastError=true)]
        static extern bool SetupDiCallClassInstaller(uint function, IntPtr list, ref Info info);
        [DllImport("setupapi.dll")]
        static extern bool SetupDiDestroyDeviceInfoList(IntPtr list);

        public static void Create() {
            Guid type = new Guid("4d36e97d-e325-11ce-bfc1-08002be10318");
            IntPtr list = SetupDiCreateDeviceInfoList(ref type, IntPtr.Zero);
            if (list == new IntPtr(-1)) throw new Win32Exception();
            try {
                Info info = new Info();
                info.size = (uint)Marshal.SizeOf(typeof(Info));
                byte[] ids = Encoding.Unicode.GetBytes(@"Root\SarienI8042Vhf" + "\0\0");
                if (!SetupDiCreateDeviceInfo(list, "System", ref type, null, IntPtr.Zero, 1, ref info) ||
                    !SetupDiSetDeviceRegistryProperty(list, ref info, 1, ids, (uint)ids.Length) ||
                    !SetupDiCallClassInstaller(0x19, list, ref info)) // DIF_REGISTERDEVICE
                    throw new Win32Exception();
            } finally { SetupDiDestroyDeviceInfoList(list); }
        }
    }
}
