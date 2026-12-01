using System;
using System.Text;

namespace ThorVT100 {
// Byte-oriented terminal core; transport must deliver all bytes in order.
public sealed class Screen {
 public const int Cols=80, Rows=24;
 public readonly char[,] Cells=new char[Rows,Cols];
 public readonly byte[,] Style=new byte[Rows,Cols];
 public int X,Y; public bool Cursor=true, ApplicationKeys;
 public delegate void ReplyHandler(byte[] data);
 public event ReplyHandler Reply;
 int state,top,bottom=Rows-1,sx,sy; byte attr; bool wrap;
 StringBuilder seq=new StringBuilder();
 static readonly string High="ЂЃ‚ѓ„…†‡€‰Љ‹ЊЌЋЏђ‘’“”•–—\u0098™љ›њќћџ\u00a0ЎўЈ¤Ґ¦§Ё©Є«¬\u00ad®Ї°±Ііґµ¶·ё№є»јЅѕї";
 public static char Decode(byte b) {return b<128?(char)b:b>=192?(char)(0x410+b-192):High[b-128];}
 public static byte Encode(char c) {if(c<128)return (byte)c;if(c>=0x410&&c<=0x44f)return (byte)(192+c-0x410);int i=High.IndexOf(c);return i<0?(byte)'?':(byte)(128+i);}
 public static byte[] EncodeText(string s){byte[] b=new byte[s.Length];for(int i=0;i<b.Length;i++)b[i]=Encode(s[i]);return b;}
 public Screen(){Reset();}
 void Blank(int y,int a,int b){for(int x=a;x<=b;x++){Cells[y,x]=' ';Style[y,x]=attr;}}
 public void Reset(){X=Y=sx=sy=top=0;bottom=Rows-1;attr=0;state=0;wrap=false;Cursor=true;ApplicationKeys=false;for(int y=0;y<Rows;y++)Blank(y,0,Cols-1);}
 int Clamp(int v,int lo,int hi){return Math.Max(lo,Math.Min(hi,v));}
 void Scroll(bool reverse){
  if(reverse){for(int y=bottom;y>top;y--)for(int x=0;x<Cols;x++){Cells[y,x]=Cells[y-1,x];Style[y,x]=Style[y-1,x];}Blank(top,0,Cols-1);}
  else{for(int y=top;y<bottom;y++)for(int x=0;x<Cols;x++){Cells[y,x]=Cells[y+1,x];Style[y,x]=Style[y+1,x];}Blank(bottom,0,Cols-1);}
 }
 void LF(){wrap=false;if(Y==bottom)Scroll(false);else Y=Math.Min(Rows-1,Y+1);}
 void Send(string s){if(Reply!=null)Reply(Encoding.ASCII.GetBytes(s));}
 public void Feed(byte[] b){for(int i=0;i<b.Length;i++)Feed(b[i]);}
 public void Feed(byte b){
  if(b==24||b==26){state=0;return;}
  if(state==3){state=0;return;} // Character-set designation; CP1251 is fixed.
  if(state==4){if(b==7)state=0;else if(b==27)state=5;return;}
  if(state==5){state=b==(byte)'\\'?0:4;return;}
  if(b==27){state=1;return;}
  if(state==1){state=0;switch((char)b){
   case '[':seq.Length=0;state=2;break;case ']':state=4;break;
   case '(':case ')':state=3;break;case '7':sx=X;sy=Y;break;
   case '8':X=sx;Y=sy;wrap=false;break;case 'D':LF();break;
   case 'E':X=0;LF();break;case 'M':if(Y==top)Scroll(true);else Y=Math.Max(0,Y-1);break;
   case 'c':Reset();break;case 'Z':Send("\x1b[?1;0c");break;
  }return;}
  if(state==2){if(b>=0x40&&b<=0x7e){CSI((char)b,seq.ToString());state=0;}else if(seq.Length<80)seq.Append((char)b);else state=0;return;}
  if(b==13){X=0;wrap=false;return;}if(b==10||b==11||b==12){LF();return;}
  if(b==8){X=Math.Max(0,X-1);wrap=false;return;}if(b==9){X=Math.Min(Cols-1,((X/8)+1)*8);wrap=false;return;}
  if(b<32||b==127)return;
  if(wrap){X=0;LF();}Cells[Y,X]=Decode(b);Style[Y,X]=attr;if(X==Cols-1)wrap=true;else X++;
 }
 void CSI(char c,string s){
  bool priv=s.StartsWith("?");if(priv)s=s.Substring(1);
  string[] fields=s.Split(';');int[] p=new int[fields.Length];
  for(int i=0;i<p.Length;i++){try{p[i]=fields[i].Length==0?0:int.Parse(fields[i]);}catch{p[i]=0;}}
  int n=p[0]==0?1:p[0];wrap=false;
  if(priv){if(c=='h'||c=='l')for(int i=0;i<p.Length;i++){if(p[i]==25)Cursor=c=='h';if(p[i]==1)ApplicationKeys=c=='h';}return;}
  switch(c){
   case 'A':Y=Math.Max(0,Y-n);break;case 'B':Y=Math.Min(Rows-1,Y+n);break;
   case 'C':X=Math.Min(Cols-1,X+n);break;case 'D':X=Math.Max(0,X-n);break;
   case 'G':X=Clamp(n-1,0,Cols-1);break;
   case 'H':case 'f':Y=Clamp(n-1,0,Rows-1);X=Clamp(p.Length>1&&p[1]>0?p[1]-1:0,0,Cols-1);break;
   case 'J':if(p[0]==0){Blank(Y,X,Cols-1);for(int y=Y+1;y<Rows;y++)Blank(y,0,Cols-1);}else if(p[0]==1){for(int y=0;y<Y;y++)Blank(y,0,Cols-1);Blank(Y,0,X);}else if(p[0]==2)for(int y=0;y<Rows;y++)Blank(y,0,Cols-1);break;
   case 'K':Blank(Y,p[0]==0?X:0,p[0]==1?X:Cols-1);break;
   case 'm':for(int i=0;i<p.Length;i++){if(p[i]==0)attr=0;else if(p[i]==1)attr|=1;else if(p[i]==7)attr|=2;else if(p[i]==22)attr&=254;else if(p[i]==27)attr&=253;}break;
   case 'r':int a=Clamp(n-1,0,Rows-1),z=Clamp(p.Length>1&&p[1]>0?p[1]-1:Rows-1,0,Rows-1);if(a<z){top=a;bottom=z;X=Y=0;}break;
   case 's':sx=X;sy=Y;break;case 'u':X=sx;Y=sy;break;
   case 'n':if(p[0]==5)Send("\x1b[0n");else if(p[0]==6)Send("\x1b["+(Y+1)+";"+(X+1)+"R");break;
   case 'c':Send("\x1b[?1;0c");break;
  }
 }
}
}
