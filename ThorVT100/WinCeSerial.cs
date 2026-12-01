using System;
using System.Runtime.InteropServices;
namespace ThorVT100 {
// WinCE driver API, bypassing System.IO.Ports compatibility differences.
public sealed class WinCeSerial {
 IntPtr handle=new IntPtr(-1);IntPtr buffer=IntPtr.Zero;
 [StructLayout(LayoutKind.Sequential)] struct Dcb {
  public uint Length,Baud,Flags;public ushort Reserved,XonLim,XoffLim;
  public byte ByteSize,Parity,StopBits,XonChar,XoffChar,ErrorChar,EofChar,EvtChar;public ushort Reserved1;
 }
 [StructLayout(LayoutKind.Sequential)] struct Timeouts {public uint ReadInterval,ReadMultiplier,ReadConstant,WriteMultiplier,WriteConstant;}
 [DllImport("coredll.dll",SetLastError=true,CharSet=CharSet.Unicode)] static extern IntPtr CreateFile(string name,uint access,uint share,IntPtr security,uint creation,uint flags,IntPtr template);
 [DllImport("coredll.dll",SetLastError=true)] static extern bool CloseHandle(IntPtr h);
 [DllImport("coredll.dll",SetLastError=true)] static extern bool GetCommState(IntPtr h,ref Dcb d);
 [DllImport("coredll.dll",SetLastError=true)] static extern bool SetCommState(IntPtr h,ref Dcb d);
 [DllImport("coredll.dll",SetLastError=true)] static extern bool SetCommTimeouts(IntPtr h,ref Timeouts t);
 [DllImport("coredll.dll",SetLastError=true)] static extern bool ReadFile(IntPtr h,IntPtr b,uint n,out uint read,IntPtr overlapped);
 [DllImport("coredll.dll",SetLastError=true)] static extern bool WriteFile(IntPtr h,IntPtr b,uint n,out uint written,IntPtr overlapped);
 static Exception Error(string stage){return new Exception(stage+" Win32="+Marshal.GetLastWin32Error());}
 public void Open(){
  handle=CreateFile("COM2:",0xc0000000,0,IntPtr.Zero,3,0,IntPtr.Zero);
  if(handle==new IntPtr(-1))throw Error("CreateFile COM2:");
  try{
   Dcb d=new Dcb();d.Length=(uint)Marshal.SizeOf(typeof(Dcb));
   if(!GetCommState(handle,ref d))throw Error("GetCommState");
   d.Baud=115200;d.ByteSize=8;d.Parity=0;d.StopBits=0;
   d.Flags=0x1011; // binary, DTR enabled, RTS enabled; CTS/DSR/XON/XOFF disabled.
   if(!SetCommState(handle,ref d))throw Error("SetCommState 115200 8N1");
   Timeouts t=new Timeouts();t.ReadInterval=0xffffffff;t.WriteConstant=500;
   if(!SetCommTimeouts(handle,ref t))throw Error("SetCommTimeouts");
   buffer=Marshal.AllocHGlobal(512);
  }catch{Close();throw;}
 }
 public int Read(byte[] b){uint n;if(!ReadFile(handle,buffer,(uint)Math.Min(512,b.Length),out n,IntPtr.Zero))throw Error("ReadFile");if(n>0)Marshal.Copy(buffer,b,0,(int)n);return (int)n;}
 public void Write(byte[] b){int offset=0;while(offset<b.Length){int n=Math.Min(512,b.Length-offset);Marshal.Copy(b,offset,buffer,n);uint sent;if(!WriteFile(handle,buffer,(uint)n,out sent,IntPtr.Zero))throw Error("WriteFile");if(sent==0)throw new Exception("WriteFile returned zero bytes");offset+=(int)sent;}}
 public void Close(){if(handle!=new IntPtr(-1)){CloseHandle(handle);handle=new IntPtr(-1);}if(buffer!=IntPtr.Zero){Marshal.FreeHGlobal(buffer);buffer=IntPtr.Zero;}}
}
}
