using System;
using System.Text;
using ThorVT100;
class CoreTests {
 static int checks;
 static void Check(bool v,string name){if(!v)throw new Exception(name);checks++;}
 static void Feed(Screen s,string x){s.Feed(Encoding.ASCII.GetBytes(x));}
 static string Row(Screen s,int y){StringBuilder b=new StringBuilder();for(int x=0;x<Screen.Cols;x++)b.Append(s.Cells[y,x]);return b.ToString();}
 static void Main(){
  for(int b=0;b<256;b++)Check(Screen.Encode(Screen.Decode((byte)b))==b,"CP1251 roundtrip "+b);
  Screen s=new Screen();s.Feed(new byte[]{0xcf,0xd0,0xc8,0xc2,0xc5,0xd2});Check(Row(s,0).StartsWith("ПРИВЕТ"),"CP1251 receive");
  Feed(s,"\x1b[2J\x1b[3;5HX");Check(s.Cells[2,4]=='X'&&s.Cells[0,0]==' ',"CUP ED");
  Feed(s,"\x1b[7mY\x1b[0mZ");Check(s.Style[2,5]==2&&s.Style[2,6]==0,"SGR");
  byte[] reply=null;s.Reply+=delegate(byte[] b){reply=b;};Feed(s,"\x1b[6n");Check(Encoding.ASCII.GetString(reply)=="\x1b[3;8R","DSR");
  Feed(s,"\x1b[?1h\x1b[?25l");Check(s.ApplicationKeys&&!s.Cursor,"DEC modes");
  s.Reset();Feed(s,new string('A',80)+"B");Check(s.Cells[1,0]=='B',"wrap");
  s.Reset();Feed(s,"ABC\rZ");Check(Row(s,0).StartsWith("ZBC"),"CR overwrite");
  s.Reset();Feed(s,"\x1b[2;3r\x1b[3;1Hline\n");Check(Row(s,1).StartsWith("line")&&s.Cells[2,0]==' ',"scroll region");
  Console.WriteLine("PASS "+checks+" checks");
 }
}
