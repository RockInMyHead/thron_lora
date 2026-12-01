using System;
using System.Drawing;
using System.IO;
using System.Text;
using System.Windows.Forms;
namespace ThorVT100 {
sealed class TerminalView:Control {
 readonly SolidBrush white=new SolidBrush(Color.White),black=new SolidBrush(Color.Black); readonly Pen cursorPen=new Pen(Color.Lime);
 public Screen Model; Font normal=new Font("Courier New",9,FontStyle.Regular),bold=new Font("Courier New",9,FontStyle.Bold);
 protected override void Dispose(bool disposing){if(disposing){normal.Dispose();bold.Dispose();white.Dispose();black.Dispose();cursorPen.Dispose();}base.Dispose(disposing);}
 protected override void OnPaint(PaintEventArgs e){
  e.Graphics.Clear(Color.Black);if(Model==null)return;
  float w=(float)ClientSize.Width/Screen.Cols,h=(float)ClientSize.Height/Screen.Rows;
  lock(Model){for(int y=0;y<Screen.Rows;y++)for(int x=0;x<Screen.Cols;x++){
   bool inverse=(Model.Style[y,x]&2)!=0;Rectangle rect=new Rectangle((int)(x*w),(int)(y*h),(int)Math.Ceiling(w),(int)Math.Ceiling(h));
   if(inverse)e.Graphics.FillRectangle(white,rect);
   if(Model.Cells[y,x]!=' ')e.Graphics.DrawString(Model.Cells[y,x].ToString(),(Model.Style[y,x]&1)!=0?bold:normal,inverse?black:white,x*w,y*h);
  }
  if(Model.Cursor)e.Graphics.DrawLine(cursorPen,(int)(Model.X*w),(int)((Model.Y+1)*h-1),(int)((Model.X+1)*w-1),(int)((Model.Y+1)*h-1));
  }
 }
}
public sealed class MainForm:Form {
 Screen screen=new Screen();WinCeSerial port;TerminalView view=new TerminalView();
 Button connect=new Button(),send=new Button();TextBox input=new TextBox();Label status=new Label();Timer timer=new Timer();
 bool dirty=true;uint rx,tx;int ticks;uint previousRx,previousTx;string lastError="";
 public MainForm(){
  Text="Thor VT100 / CP1251 - COM2 115200";WindowState=FormWindowState.Maximized;KeyPreview=true;
  connect.Text="Connect";send.Text="Send + CR";status.Text="Disconnected";
  view.Model=screen;Controls.Add(view);Controls.Add(connect);Controls.Add(send);Controls.Add(input);Controls.Add(status);
  connect.Click+=delegate{if(port==null)Open();else ClosePort();};send.Click+=delegate{SendLine();};
  input.KeyDown+=delegate(object o,KeyEventArgs e){if(e.KeyCode==Keys.Enter){SendLine();e.Handled=true;}};
  view.KeyPress+=delegate(object o,KeyPressEventArgs e){Write(Screen.EncodeText(e.KeyChar.ToString()));e.Handled=true;};
  view.KeyDown+=delegate(object o,KeyEventArgs e){string s=null,p=screen.ApplicationKeys?"\x1bO":"\x1b[";
   switch(e.KeyCode){case Keys.Up:s=p+"A";break;case Keys.Down:s=p+"B";break;case Keys.Right:s=p+"C";break;case Keys.Left:s=p+"D";break;
    case Keys.F1:s="\x1bOP";break;case Keys.F2:s="\x1bOQ";break;case Keys.F3:s="\x1bOR";break;case Keys.F4:s="\x1bOS";break;
    case Keys.F5:s="\x1b[15~";break;case Keys.F6:s="\x1b[17~";break;case Keys.F7:s="\x1b[18~";break;case Keys.F8:s="\x1b[19~";break;
    case Keys.F9:s="\x1b[20~";break;case Keys.F10:s="\x1b[21~";break;case Keys.Delete:s="\x1b[3~";break;
   }if(s!=null){Write(Encoding.ASCII.GetBytes(s));e.Handled=true;}};
  screen.Reply+=delegate(byte[] b){Write(b);};Resize+=delegate{LayoutControls();};
  timer.Interval=50;timer.Tick+=delegate{Poll();};timer.Enabled=true;LayoutControls();
 }
 void LayoutControls(){int w=ClientSize.Width,h=ClientSize.Height;connect.Bounds=new Rectangle(0,0,100,28);status.Bounds=new Rectangle(105,4,Math.Max(1,w-105),24);view.Bounds=new Rectangle(0,30,w,Math.Max(24,h-64));input.Bounds=new Rectangle(0,h-30,Math.Max(1,w-105),28);send.Bounds=new Rectangle(Math.Max(0,w-100),h-30,100,28);dirty=true;}
 void Log(Exception e){try{string path=System.IO.Path.GetDirectoryName(System.Reflection.Assembly.GetExecutingAssembly().GetName().CodeBase)+"\\ThorVT100-errors.log";using(StreamWriter w=new StreamWriter(path,true)){w.WriteLine(DateTime.Now.ToString("s")+" "+e.ToString());}}catch{}}
 void Open(){try{port=new WinCeSerial();port.Open();screen.Reset();rx=tx=previousRx=previousTx=0;lastError="";connect.Text="Disconnect";status.Text="Connected CP1251 / 80x24";view.Focus();dirty=true;}catch(Exception e){ClosePort();status.Text=e.Message;Log(e);}}
 void ClosePort(){WinCeSerial p=port;port=null;if(p!=null){try{p.Close();}catch{}}connect.Text="Connect";status.Text="Disconnected";}
 void Write(byte[] b){if(port==null)return;try{port.Write(b);tx+=(uint)b.Length;}catch(Exception e){lastError=e.Message;Log(e);}}
 void SendLine(){Write(Screen.EncodeText(input.Text+"\r"));input.Text="";input.Focus();}
 void Poll(){
  if(port!=null){try{int budget=4096;while(budget>0){byte[] b=new byte[Math.Min(512,budget)];int got=port.Read(b);if(got<=0)break;rx+=(uint)got;budget-=got;lock(screen){for(int i=0;i<got;i++)screen.Feed(b[i]);}dirty=true;}}catch(Exception e){lastError=e.Message;Log(e);}}
  if(++ticks>=20){ticks=0;if(port!=null)status.Text="RX "+rx+" TX "+tx+" | RX "+(rx-previousRx)+" TX "+(tx-previousTx)+" B/interval";previousRx=rx;previousTx=tx;}
  if(lastError.Length>0){string e=lastError;ClosePort();status.Text=e;lastError="";}
  if(dirty){view.Invalidate();dirty=false;}
 }
 protected override void OnClosed(EventArgs e){timer.Enabled=false;ClosePort();base.OnClosed(e);}
 [MTAThread] public static void Main(){Application.Run(new MainForm());}
}
}
