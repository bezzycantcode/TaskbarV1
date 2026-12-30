// An open folder: its name on top, its apps in a grid. Apps can be dragged to another place, or out on to the bar.
string folderPanel(const App& f){ return "fold:"+narrow(f.aumid); }
static bool naming=false,nameAll=false; static wstring nameNow; static string nameNext; static AppP held; static float heldX=0,heldY=0,offX=0,offY=0,fscr=0; static bool lifting=false; static std::map<const App*,D2D1_POINT_2F> at_; static double foldT=0;
static const float CELL=88,CELLH=92,ICO=46;
void folderRename(const string& p){ nameNext=p; }
static AppP folderBy(const string& id){ for(auto&a:apps)if(a->folder&&folderPanel(*a)==id)return a; return 0; }
static int foldCols(int n){ return n>9?4:3; }
static float folderW(const string& id){ auto f=folderBy(id); return 2*16+CELL*foldCols(f?folderApps(*f).size():0); }
static void folderOpened(const string& id){ auto f=folderBy(id); naming=f&&nameNext==id; nameAll=naming; nameNext=""; nameNow=f?f->name:L""; held=0; lifting=false; at_.clear(); fscr=0; }
static void nameDone(const AppP& f){ naming=false; while(!nameNow.empty()&&iswspace(nameNow.back()))nameNow.pop_back(); f->name=nameNow.empty()?L"Folder":nameNow; savePinsFromApps(); barInvalidate(); settingsInvalidate(); }
static float folderP(const string& id){
  AppP f=folderBy(id); if(!f){ I->after=[]{ popClose(); }; return 120; } auto v=folderApps(*f); int n=v.size(),cols=foldCols(n),rows=std::max(1,(n+cols-1)/cols); const float X=16,Y=62; float vis=std::min(rows*CELLH,std::max(CELLH,I->maxH-Y-14)),mx=rows*CELLH-vis,H=Y+vis+14; bool anim=false;
  // the name
  float nw=std::min(W-60,gfx::measure(naming?nameNow:f->name,18,700)+30); RectF nb=RC(W/2-std::max(nw,120.f)/2,14,std::max(nw,120.f),36);
  if(naming){ if(nameAll&&!I->chars.empty()){ nameAll=false; if(I->chars[0]!=8&&I->chars[0]!=127){ nameNow=L""; } else { nameNow=L""; I->chars.erase(0,1); } } if(typeInto(nameNow,40)){ f->name=nameNow.empty()?L"Folder":nameNow; savePinsFromApps(); barInvalidate(); } nb=RC(24,14,W-48,36); gfx::fill(nb,11,alpha(fg,.10f)); gfx::stroke(nb,11,ac(),1.5f); float tw=std::min(W-90,gfx::measure(nameNow,16,600)); if(nameAll&&!nameNow.empty())gfx::fill(RC(W/2-tw/2-3,21,tw+6,22),4,alpha(ac(),.45f)); gfx::text(nameNow.empty()?L"Folder name":nameNow,RC(34,14,W-68,36),16,nameNow.empty()?dim:fg,gfx::C,600); if(!nameAll&&!nameNow.empty()&&(GetTickCount()/530)&1)gfx::line(W/2+tw/2+2,23,W/2+tw/2+2,41,ac(),1.6f);
    if(I->enter){ I->enter=false; nameDone(f); } else if(I->clicked){ if(!over(nb))nameDone(f); else { nameAll=false; I->clicked=false; } } }
  else { if(over(nb)&&!held)gfx::fill(nb,11,hv); gfx::text(f->name,RC(24,14,W-48,36),18,fg,gfx::C,700); if(press(nb)&&!held){ naming=nameAll=true; nameNow=f->name; popRedraw(); } }
  if(I->wheel){ fscr-=I->wheel/120.f*CELLH*.6f; } fscr=std::max(0.f,std::min(fscr,mx));
  double t=secs(); static double last; float k=cfg.animate?(float)(1-exp(-std::min(.05,t-last)/.06)):1; last=t; auto home=[&](int i){ int left=i>=(rows-1)*cols?n-(rows-1)*cols:cols; float pad=rows==1?(cols-left)*CELL/2:0; return D2D1_POINT_2F{X+pad+(i%cols)*CELL,Y-fscr+(i/cols)*CELLH}; };
  // moving an app about
  if(held){ if(!I->down){ if(lifting){ savePinsFromApps(); barInvalidate(); } else { AppP a=held; POINT at=I->anchor; bool fresh=GetKeyState(VK_SHIFT)<0||a->wins.empty(); a->flash=false; I->after=[a,at,fresh]{ popClose(); if(fresh)launchApp(a); else if(a->wins.size()==1)activateWin(a->wins[0]); else barTell(a,at); }; } held=0; lifting=false; popRedraw(); }
    else { if(!lifting&&(fabsf(I->mx-heldX)>6||fabsf(I->my-heldY)>6))lifting=true;
      if(lifting){ if(I->mx<-14||I->my<-14||I->mx>W+14||I->my>H+14){ AppP a=held; held=0; lifting=false; I->after=[a]{ barDragOut(a); }; return H; }
        int to=-1; for(int i=0;i<n;i++){ auto p=home(i); if(inR(RC(p.x,p.y,CELL,CELLH),I->mx,I->my))to=i; } int from=std::find(v.begin(),v.end(),held)-v.begin(); if(to>=0&&to!=from&&from<n){ AppP a=held,b=v[to]; apps.erase(std::find(apps.begin(),apps.end(),a)); auto q=std::find(apps.begin(),apps.end(),b); apps.insert(to>from?q+1:q,a); v=folderApps(*f); popRedraw(); } } } }
  gfx::clip(RC(0,Y-6,W,vis+12)); auto draw=[&](const AppP& a,float x,float y,bool up){ requestIcon(a,folderIconPx()); float z=ICO*(up?1.12f:1),cx=x+CELL/2,cy=y+8+ICO/2; RectF q=RC(cx-z/2,cy-z/2,z,z); if(a->icon)gfx::image(a->icon,q); else { gfx::fill(q,z*.27f,alpha(fg,.18f)); gfx::text(appName(*a).substr(0,1),q,z*.45f,fg,gfx::C,600); } if(up)return; bool run=!a->wins.empty(); gfx::text(appName(*a),RC(x+4,y+ICO+13,CELL-8,17),11.5f,fg,gfx::C,run?600:400); if(run)gfx::fill(RC(cx-(a->flash?8:4),y+ICO+32,a->flash?16:8,3),1.5f,a->flash?ac():alpha(ac(),.9f)); };
  for(int i=0;i<n;i++){ auto p=home(i); auto j=at_.find(v[i].get()); if(j==at_.end())j=at_.insert({v[i].get(),p}).first; auto&q=j->second; if(held){ q.x+=(p.x-q.x)*k; q.y+=(p.y-q.y)*k; if(fabsf(p.x-q.x)+fabsf(p.y-q.y)>.4f)anim=true; else q=p; } else if(fabsf(p.x-q.x)+fabsf(p.y-q.y)>.4f&&!I->wheel&&cfg.animate){ q.x+=(p.x-q.x)*k; q.y+=(p.y-q.y)*k; anim=true; } else q=p;
    if(lifting&&v[i]==held)continue; RectF c=RC(q.x+3,q.y+1,CELL-6,CELLH-4); bool ov=over(c)&&I->my>Y-6&&I->my<Y+vis&&!lifting; if(ov||v[i]==held)gfx::fill(c,14,alpha(fg,I->down?.15f:.09f)); draw(v[i],q.x,q.y,false);
    if(ov&&press(c)){ held=v[i]; heldX=I->mx; heldY=I->my; offX=I->mx-q.x; offY=I->my-q.y; lifting=false; }
    if(ov&&I->rclicked){ I->rclicked=false; AppP a=v[i],ff=f; POINT at=I->anchor; vector<MenuItem> m; m.push_back({appName(*a).empty()?L"Open":appName(*a),[a]{ launchApp(a); }}); m.push_back({L"Run as administrator",[a]{ launchApp(a,true); }}); m.push_back({L"",0,true}); m.push_back({L"Rename",[a,at]{ popRename(appId(*a),at); }}); m.push_back({L"Take out of the folder",[a,ff]{ a->fold=L""; a->iconPx=0; string id=appId(*ff); for(auto&g:cfg.groups){ auto q=std::find(g.ids.begin(),g.ids.end(),id); if(q!=g.ids.end()){ g.ids.insert(q+1,appId(*a)); break; } } apps.erase(std::find(apps.begin(),apps.end(),a)); auto q=std::find(apps.begin(),apps.end(),ff); apps.insert(q==apps.end()?q:q+1,a); savePinsFromApps(); barInvalidate(); }}); m.push_back({L"Unpin",[a]{ a->pinned=false; savePinsFromApps(); refreshApps(); barInvalidate(); }}); if(!a->wins.empty())m.push_back({a->wins.size()==1?L"Close window":L"Close all windows",[a]{ for(HWND h:a->wins)PostMessageW(h,WM_SYSCOMMAND,SC_CLOSE,0); }}); I->after=[m,at]{ popClose(); popMenu(m,at); }; } }
  gfx::unclip(); if(lifting&&held)draw(held,I->mx-offX,I->my-offY,true); if(mx>0){ float bh=std::max(24.f,vis*vis/(rows*CELLH)); gfx::fill(RC(W-6,Y+(vis-bh)*fscr/mx,3,bh),1.5f,alpha(fg,.25f)); }
  if(anim)popRedraw(); return H; }
// ---- giving something on the bar another name ----
static wstring newName; static bool newAll=false; // newAll = the old name is selected, so typing replaces it
void popRename(const string& id,POINT at){ popPanel("name:"+id,at); }
static void renameOpened(const string& p){ newName=itemName(p.substr(5)); newAll=true; }
static float renameP(const string& p){
  string id=p.substr(5); wstring def=itemName(id,false); title(L"Rename"); gfx::text(def,RC(M,42,W-2*M,18),12,dim);
  if(newAll&&!I->chars.empty()){ newAll=false; newName=L""; if(I->chars[0]==8||I->chars[0]==127)I->chars.erase(0,1); } typeInto(newName,60);
  RectF b=RC(M,70,W-2*M,38); gfx::fill(b,rr()+1,alpha(fg,.08f)); gfx::stroke(b,rr()+1,ac(),1.4f); float full=gfx::measure(newName,14,500),tw=std::min(W-2*M-28,full); if(newAll&&!newName.empty())gfx::fill(RC(M+10,79,tw+6,20),4,alpha(ac(),.45f)); gfx::clip(RC(M+12,70,W-2*M-24,38)); gfx::text(newName.empty()?def:newName,RC(M+13-(full-tw),70,std::max(full+10,W-2*M-26),38),14,newName.empty()?dim:fg,gfx::L,500); gfx::unclip(); if(!newAll&&(GetTickCount()/530)&1){ float x=M+14+(newName.empty()?0:tw); gfx::line(x,80,x,98,ac(),1.6f); } if(over(b)&&I->clicked){ newAll=false; I->clicked=false; }
  float bw=(W-2*M-8)/2; bool back=!givenName(id).empty()&&btn(RC(M,120,bw,34),L"Original name"); if(back)newName=L""; if(btn(RC(W-M-bw,120,bw,34),L"Save",true)||I->enter||back){ I->enter=false; wstring n=newName; I->after=[id,n]{ popClose(); giveName(id,n); }; }
  return 170; }
