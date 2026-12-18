// Apps > SSH. Banana's SDL driver maps the lower touchscreen into the bottom half of a stacked window.
#include "recent.h"
#include "skyline.h"
#include <SDL.h>
#include <SDL_ttf.h>
#include <map>
#include <memory>

using std::string;
using Color = Uint32;
constexpr Color base = 0x000000, panel = 0x101213, key = 0x1b1e21, special = 0x282d30, dim = 0x9da9ad,
	ink = 0xdce4e7, accent = 0x5ce6bd, flash = 0xabffe0, red = 0xff8795;

struct View {
	SDL_Surface *out;
	int w, h;
	TTF_Font *small, *normal, *large, *mono, *prompt;
	SDL_Surface *banner=skyline();
	std::map<Uint32, SDL_Surface*> glyphs;
	int px(int x) const { return (x*w+320)/640; }
	View(SDL_Surface *s, const char *ui, const char *fixed) : out(s), w(s->w), h(s->h/2)
	{
		prompt = TTF_OpenFont(fixed, px(22));
		small = TTF_OpenFont(ui, px(15));
		normal = TTF_OpenFont(ui, px(20));
		large = TTF_OpenFont(ui, px(32));
		// JetBrains Mono advances 0.6 em per column. Use whole pixels at both native resolutions.
		mono = TTF_OpenFont(fixed, (w/Session::cols)*5/3);
		if (mono) TTF_SetFontHinting(mono, TTF_HINTING_LIGHT);
		if (!mono) mono = TTF_OpenFont(ui, w/58);
	}
	~View()
	{
		for (auto& g : glyphs) SDL_FreeSurface(g.second);
		SDL_FreeSurface(banner);
		for (auto f : {small,normal,large,mono,prompt}) if (f) TTF_CloseFont(f);
	}
	void fill(SDL_Rect r, Color color)
	{
		SDL_FillRect(out, &r, SDL_MapRGB(out->format, color>>16, color>>8, color));
	}
	void box(int x, int y, int width, int height, Color color)
	{
		fill({px(x),px(y),px(x+width)-px(x),px(y+height)-px(y)}, color);
	}
	void text(TTF_Font *font, int x, int y, const string& s, Color color, bool center=false)
	{
		if (s.empty()) return;
		SDL_Color c{Uint8(color>>16),Uint8(color>>8),Uint8(color),255};
		auto *label = TTF_RenderUTF8_Blended(font, s.c_str(), c);
		if (!label) return;
		SDL_Rect r{px(x)-(center ? label->w/2 : 0), px(y)-label->h/2, 0, 0};
		SDL_BlitSurface(label, nullptr, out, &r);
		SDL_FreeSurface(label);
	}
	void terminal(Session& t)
	{
		const int cw = w/Session::cols, ch = h/Session::rows;
		const int left = (w-cw*Session::cols)/2, top = (h-ch*Session::rows)/2;
		VTermPos pos{};
		vterm_state_get_cursorpos(vterm_obtain_state(t.vt), &pos);
		auto rgb = [&](VTermColor c, Color fallback) -> Color {
			if (VTERM_COLOR_IS_DEFAULT_FG(&c) || VTERM_COLOR_IS_DEFAULT_BG(&c)) return fallback;
			vterm_screen_convert_color_to_rgb(t.screen, &c);
			return (c.rgb.red<<16) | (c.rgb.green<<8) | c.rgb.blue;
		};
		for (int y=0; y<Session::rows; y++) for (int x=0; x<Session::cols; x++) {
			auto c = t.cell(y,x);
			Color fg = rgb(c.fg,ink), bg = rgb(c.bg,base);
			if (c.attrs.reverse) std::swap(fg,bg);
			if (t.cursor && !t.offset && t.master>=0 && pos.row==y && pos.col==x) { fg=base; bg=accent; }
			const int gx = left+cw*x, gy = top+ch*y;
			if (bg!=base) fill({gx,gy,cw,ch},bg);
			if (c.attrs.underline) fill({gx,gy+ch-2,cw,1},fg);
			Uint32 cp = c.chars[0];
			if (cp<=32 || cp>0x10ffff) continue;
			if (glyphs.size()>=1024) {
				for (auto& g : glyphs) SDL_FreeSurface(g.second);
				glyphs.clear();
			}
			auto& glyph = glyphs[cp];
			if (!glyph) glyph = TTF_RenderGlyph32_Blended(mono, cp, {255,255,255,255});
			if (!glyph) continue;
			SDL_SetSurfaceColorMod(glyph, fg>>16, fg>>8, fg);
			SDL_Rect r{gx+(cw-glyph->w)/2,gy+(ch-glyph->h)/2,0,0};
			SDL_BlitSurface(glyph,nullptr,out,&r);
		}
	}
};

struct App {
	struct Button { int x,y,w,h; string label; };
	Recent recent;
	bool showRecent=false, saveFailed=false;
	int first=0, removing=-1;
	int hitX=-1, hitY=-1;
	Uint32 until=0;
	SDL_FingerID held=-1;
	string preview;

	explicit App(const string& file="") : recent(file), showRecent(!recent.items.empty()) {}

	bool pump()
	{
		if (!term) return false;
		bool wasReady=term->authenticated;
		bool changed=term->pump();
		if (!wasReady && term->authenticated) saveFailed=!recent.remember(address);
		return changed;
	}

	void leave()
	{
		term.reset();
		showRecent=!recent.items.empty();
		first=0;
		shift=ctrl=alt=symbols=confirm=false;
		hitX=-1;
		preview.clear();
		held=-1;
	}

	bool expire(Uint32 now)
	{
		if (hitX<0 || !SDL_TICKS_PASSED(now,until)) return false;
		hitX=-1;
		preview.clear();
		held=-1;
		return true;
	}

	void release(SDL_FingerID id)
	{
		if (held!=id || hitX<0) return;
		held=-1;
		until=SDL_GetTicks()+135;
	}

	std::vector<Button> buttons;
	std::unique_ptr<Session> term;
	string address, error;
	bool shift=false, ctrl=false, alt=false, symbols=false, confirm=false, quit=false;

	void draw(View& v)
	{
		v.box(0,0,640,480,base);
		if (term) v.terminal(*term);
		else {
			bool recentList=showRecent && removing<0;
			if (v.banner) {
				SDL_Rect dst{0,v.px(recentList?56:0),v.w,v.px(v.banner->h*2)};
				SDL_BlitScaled(v.banner,nullptr,v.out,&dst);
			} else v.text(v.large,320,150,">_ SSH",accent,true);

			if (!recentList) {
				bool remove=removing>=0;
				auto *font=v.prompt ? v.prompt : v.normal;
				string entry=remove ? recent.items[removing] : address;
				int width=0;
				while (!entry.empty() && TTF_SizeUTF8(font,entry.c_str(),&width,nullptr)==0 && width>460) entry.erase(0,1);
				Color color=remove || !error.empty() ? red : accent;
				v.box(48,304,544,64,panel);
				v.box(48,366,544,2,color);
				v.text(font,68,335,remove?"?":">",color);
				v.text(font,99,335,entry.empty()?"user@host":entry,entry.empty()?dim:ink);
				if (!remove && !entry.empty()) v.fill({v.px(102)+width,v.px(325),v.px(11),v.px(21)},color);
				v.text(v.small,320,391,remove?"Forget this host?":error,red,true);
			}
			if (saveFailed) v.text(v.small,320,415,"Could not save recent hosts.",red,true);
			v.text(v.small,320,450,"github.com/cobanov/rgdsssh",dim,true);
		}

		v.box(0,480,640,480,base);
		buttons.clear();
		auto add = [&](int x,int y,int w,int h,const string& label, Color bg, string caption="") {
			buttons.push_back({x,y,w,h,label});
			bool host=label.find('@')!=string::npos && label.size()>1;
			bool down=hitX==x && hitY==y;
			if (down && !preview.empty()) caption=preview;
			if (down) bg=flash;
			v.box(x+4,y,w-8,h,bg);
			v.box(x+2,y+1,w-4,h-2,bg);
			v.box(x,y+4,w,h-8,bg);
			if (caption.empty()) caption=label;
			if (host) {
				int width=0;
				while (!caption.empty() && TTF_SizeUTF8(v.normal,caption.c_str(),&width,nullptr)==0 && width> w-76)
					caption.erase(caption.size()/2,1);
				if (caption!=label) caption.insert(caption.size()/2,"...");
				v.text(v.normal,x+16,y+h/2,caption,down?base:ink);
				v.text(v.normal,x+w-28,y+h/2,">",down?base:accent,true);
			} else v.text(caption.size()>3 ? v.small : v.normal,x+w/2,y+h/2,caption,
				bg==accent||bg==red||bg==flash?base:ink,true);
		};
		if (showRecent && !term) {
			if (removing>=0) {
				add(14,494,300,64,"Cancel",special);
				add(326,494,300,64,"Remove",red);
				return;
			}
			add(12,490,92,48,"Exit",key);
			v.text(v.small,128,514,"RECENT HOSTS",dim);
			add(430,490,198,48,"New connection",accent);
			for (int i=first;i<std::min(first+5,(int)recent.items.size());i++) {
				int y=554+(i-first)*68;
				add(12,y,506,60,recent.items[i],key);
				add(526,y,102,60,"forget"+std::to_string(i),panel,"Forget");
			}
			if (first>0) add(12,902,148,48,"Previous",key);
			if (first+5<(int)recent.items.size()) add(480,902,148,48,"Next",key);
			v.text(v.small,320,926,std::to_string(first/5+1)+" / "+std::to_string((recent.items.size()+4)/5),dim,true);
			return;
		}
		if (confirm) {
			v.text(v.normal,20,512,"Disconnect from server?",ink);
			add(365,490,118,44,"Cancel",key);
			add(491,490,139,44,"Disconnect",red);
		} else if (term) {
			bool ended=term->master<0;
			v.text(v.small,14,512,ended ? "SESSION ENDED" : term->offset ? "HISTORY" : term->authenticated?"SSH  /  LIVE":"SSH  /  SIGN IN",ended?red:accent);
			add(202,490,94,44,"Older",key);
			add(303,490,94,44,"Newer",key);
			add(404,490,80,44,"Live",key);
			add(491,490,139,44,ended?"Back":"Close",ended?accent:key);
		} else {
			add(10,490,94,44,"Exit",key);
			if (!recent.items.empty()) add(112,490,130,44,"Recent",special);
			if (!address.empty()) add(370,490,108,44,"Clear",key);
			add(491,490,139,44,"Connect",accent);
		}
		auto row = [&](int n,const std::vector<string>& labels) {
			int x=8, units=0;
			for (auto& k:labels) units+=k=="Space"?3:k=="Enter"?2:1;
			int i=0;
			for (auto& k:labels) {
				i+=k=="Space"?3:k=="Enter"?2:1;
				int next=8+624*i/units;
				bool on=(k=="Ctrl"&&ctrl)||(k=="Alt"&&alt)||(k=="Shift"&&shift)||(k=="ABC"&&symbols);
				add(x+2,545+n*68,next-x-5,62,k,k=="Enter"||on?accent:k.size()>1?special:key);
				x=next;
			}
		};
		row(0,{"Esc","Tab","Home","End","Left","Up","Down","Right","PgUp","PgDn"});
		auto chars = [&](string s) {
			std::vector<string> keys;
			for (char c:s) keys.emplace_back(1,shift&&c>='a'&&c<='z'?c-32:c);
			return keys;
		};
		row(1,chars(shift?"!@#$%^&*()":"1234567890"));
		row(2,chars(symbols?"!@#$%^&*()":"qwertyuiop"));
		auto mid=chars(symbols?"[]{}<>|~`":"asdfghjkl");
		mid.push_back("Bksp");
		row(3,mid);
		auto low=chars(symbols?"=+?;'\"\\,.":"zxcvbnm./");
		low.insert(low.begin(),"Shift");
		row(4,low);
		row(5,{"Ctrl","Alt",symbols?"ABC":"#+=","@",shift?"_":"-","Space",":","Enter"});
		// Lift printable keys above the finger. Remote commands may also ask for passwords, so only flash the key in a session.
		if (hitX>=0 && hitY>=545 && preview.size()==1 && !term) {
			int x=std::clamp(hitX-5,4,568);
			v.box(x,hitY-65,68,56,flash);
			v.box(x+29,hitY-9,10,9,flash);
			v.text(v.large,x+34,hitY-37,preview,base,true);
		}
	}

	void press(string k)
	{
		if (!term && showRecent) {
			if (removing>=0) {
				if (k=="Remove") {
					saveFailed=!recent.forget(removing);
					if (first>=(int)recent.items.size()) first=0;
					showRecent=!recent.items.empty();
				}
				removing=-1;
				return;
			}
			if (k=="Exit") quit=true;
			else if (k=="New connection") { address.clear(); error.clear(); showRecent=false; }
			else if (k=="Next" && first+5<(int)recent.items.size()) first+=5;
			else if (k=="Previous" && first>=5) first-=5;
			else if (k.size()==7 && k.compare(0,6,"forget")==0 && k[6]>='0' && k[6]<='9') {
				int i=k[6]-'0';
				if (i<(int)recent.items.size()) removing=i;
			} else if (std::find(recent.items.begin(),recent.items.end(),k)!=recent.items.end()) {
				address=k;
				showRecent=false;
				press("Connect");
			}
			return;
		}
		if (confirm) {
			if (k=="Disconnect") leave();
			if (k=="Cancel"||k=="Disconnect"||k=="Esc") confirm=false;
			return;
		}
		if (k=="Exit") { quit=true; return; }
		if (k=="Back") { leave(); return; }
		if (k=="Close") { confirm=true; return; }
		if (k=="Shift") { shift=!shift; return; }
		if (k=="Ctrl") { ctrl=!ctrl; return; }
		if (k=="Alt") { alt=!alt; return; }
		if (k=="ABC"||k=="#+=") { symbols=!symbols; shift=false; return; }
		auto mods = VTermModifier((ctrl?VTERM_MOD_CTRL:0)|(alt?VTERM_MOD_ALT:0));
		shift=ctrl=alt=false;
		if (!term) {
			error.clear();
			if (k=="Recent") { showRecent=true; first=0; symbols=false; return; }
			if (k=="Clear") { address.clear(); return; }
			if (k=="Enter"||k=="Connect") {
				Destination d;
				if (!d.parse(address)) { error="Use user@host or user@host:port (1-65535)."; return; }
				term=std::make_unique<Session>();
				if (!term->start(d)) { term.reset(); error="Could not open a terminal."; }
				symbols=false;
			} else if (k=="Bksp"&&!address.empty()) address.pop_back();
			else if (k.size()==1 && address.size()<324) address+=k;
			return;
		}
		if (k=="Older"||k=="Newer"||k=="Live") {
			if (!term->alternate) term->offset=std::clamp(k=="Live"?0:term->offset+(k=="Older"?20:-20),0,(int)term->history.size());
			return;
		}
		if (term->master<0) return;
		term->offset=0;
		static const std::map<string,VTermKey> codes={
			{"Enter",VTERM_KEY_ENTER},{"Tab",VTERM_KEY_TAB},{"Bksp",VTERM_KEY_BACKSPACE},{"Esc",VTERM_KEY_ESCAPE},
			{"Home",VTERM_KEY_HOME},{"End",VTERM_KEY_END},{"Left",VTERM_KEY_LEFT},{"Up",VTERM_KEY_UP},
			{"Down",VTERM_KEY_DOWN},{"Right",VTERM_KEY_RIGHT},{"PgUp",VTERM_KEY_PAGEUP},{"PgDn",VTERM_KEY_PAGEDOWN}
		};
		auto it=codes.find(k);
		if (it!=codes.end()) vterm_keyboard_key(term->vt,it->second,mods);
		else if (k.size()==1||k=="Space") vterm_keyboard_unichar(term->vt,k=="Space"?' ':k[0],mods);
	}
	void pad(int button)
	{
		switch (button) {
			case SDL_CONTROLLER_BUTTON_DPAD_LEFT: press("Left"); break;
			case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: press("Right"); break;
			case SDL_CONTROLLER_BUTTON_DPAD_UP: press("Up"); break;
			case SDL_CONTROLLER_BUTTON_DPAD_DOWN: press("Down"); break;
			case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: press("Older"); break;
			case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: press("Newer"); break;
			// SDL calls the east face button B. On the handheld it is marked A.
			case SDL_CONTROLLER_BUTTON_B: press(confirm?"Disconnect":term && term->master<0?"Back":"Enter"); break;
			case SDL_CONTROLLER_BUTTON_A: press(confirm?"Cancel":"Bksp"); break;
			case SDL_CONTROLLER_BUTTON_Y: press("Esc"); break;
			case SDL_CONTROLLER_BUTTON_X: press("Tab"); break;
			case SDL_CONTROLLER_BUTTON_START: press(!term?"Exit":term->master<0?"Back":"Close"); break;
		}
	}

	void touch(int x,int y,SDL_FingerID id=0)
	{
		for (auto& b:buttons)
			if (x>=b.x && x<b.x+b.w && y>=b.y && y<b.y+b.h) {
				hitX=b.x; hitY=b.y; held=id; until=SDL_GetTicks()+1500;
				preview=b.label.size()==1 && !term ? b.label : "";
				press(b.label);
				return;
			}
	}
};

#ifndef SSH_TEST
int main()
{
	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS,"0");
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER)<0 || TTF_Init()<0) return 1;
	SDL_DisplayMode mode{};
	if (SDL_GetCurrentDisplayMode(0,&mode)<0) return 1;
	SDL_Window *win=SDL_CreateWindow("RG DS SSH",0,0,mode.w,mode.h,0);
	if (!win) return 1;
	auto *surface=SDL_GetWindowSurface(win);
	if (!surface) return 1;
	{
		View v(surface,"/usr/share/banana/banana/fonts/Inter-SemiBold.ttf","fonts/JetBrainsMono-Medium.ttf");
		if (!v.small || !v.normal || !v.large || !v.mono) return 1;
		SDL_GameController *pad=nullptr;
		for (int i=0; i<SDL_NumJoysticks() && !pad; i++)
			if (SDL_IsGameController(i)) pad=SDL_GameControllerOpen(i);
		App app("data/ssh-recent");
		bool dirty=true;
		while (!app.quit) {
			SDL_Event e;
			while (SDL_PollEvent(&e)) {
				if (e.type==SDL_QUIT) app.quit=true;
				else if (e.type==SDL_CONTROLLERBUTTONDOWN) app.pad(e.cbutton.button);
				else if (e.type==SDL_FINGERDOWN) app.touch(e.tfinger.x*640,e.tfinger.y*960,e.tfinger.fingerId);
				else if (e.type==SDL_FINGERUP) app.release(e.tfinger.fingerId);
				else if (e.type==SDL_MOUSEBUTTONUP && e.button.which!=SDL_TOUCH_MOUSEID) app.release(0);
				else if (e.type==SDL_MOUSEBUTTONDOWN && e.button.which!=SDL_TOUCH_MOUSEID)
					app.touch(e.button.x*640/mode.w,e.button.y*960/mode.h);
				else if (e.type!=SDL_WINDOWEVENT) continue;
				dirty=true;
				// Refresh key labels before interpreting another tap, e.g. Shift followed by A.
				if (e.type==SDL_FINGERDOWN || e.type==SDL_MOUSEBUTTONDOWN) break;
			}
			dirty |= app.pump();
			dirty |= app.expire(SDL_GetTicks());
			if (dirty) { app.draw(v); SDL_UpdateWindowSurface(win); dirty=false; }
			SDL_Delay(12);
		}
		if (pad) SDL_GameControllerClose(pad);
	}
	SDL_DestroyWindow(win);
	TTF_Quit();
	SDL_Quit();
}
#endif
