#define SSH_TEST
#include "main.cpp"
#include <cassert>
#include <cstdio>

static string contents(Session& session)
{
	string result;
	for (int y=0; y<Session::rows; y++) {
		for (int x=0; x<Session::cols; x++) {
			auto ch=session.cell(y,x).chars[0];
			result+=ch>0 && ch<128 ? char(ch) : ' ';
		}
		result+='\n';
	}
	return result;
}

static void waitFor(App& a,const string& marker)
{
	auto& t=*a.term;
	for (int i=0; i<500; i++) {
		a.pump();
		if (contents(t).find(marker)!=string::npos) return;
		usleep(10000);
	}
	fprintf(stderr,"Timed out waiting for %s\n",marker.c_str());
	exit(1);
}

static void type(App& a,const string& text)
{
	for (char c:text) a.press(string(1,c));
	a.press("Enter");
}

static void renderTest(const char *ui,const char *mono,int width)
{
	SDL_Surface *out=SDL_CreateRGBSurfaceWithFormat(0,width,width*3/2,32,SDL_PIXELFORMAT_ARGB8888);
	assert(out);
	{
		View view(out,ui,mono);
		assert(view.banner && view.prompt && view.mono && view.small && view.normal && view.large);
		App a;
		a.draw(view);
		SDL_SaveBMP(out,("start-"+std::to_string(width)+".bmp").c_str());
		auto tap=[&](const string& label) {
			a.draw(view);
			for (auto& b:a.buttons) if (b.label==label) { a.touch(b.x+b.w/2,b.y+b.h/2); return; }
			fprintf(stderr,"Missing key %s\n",label.c_str()); assert(false);
		};
		tap("Shift"); tap("A"); assert(a.preview=="A"); tap("Bksp");
		for (char c:string("alex@192.168.1.20:2222")) tap(string(1,c));
		assert(a.address=="alex@192.168.1.20:2222");
		a.draw(view);
		SDL_SaveBMP(out,("login-"+std::to_string(width)+".bmp").c_str());
		a.term=std::make_unique<Session>();
		auto& t=*a.term;
		const string sample="Welcome to Debian GNU/Linux\r\n\r\n"
			"\033[1;32malex@studio\033[0m:\033[1;34m~\033[0m$ uname -m\r\naarch64\r\n"
			"\033[1;32malex@studio\033[0m:\033[1;34m~\033[0m$ ls\r\n"
			"\033[1;34mDocuments   Downloads   Projects\033[0m   notes.txt\r\n\r\n"
			"\033[1;32malex@studio\033[0m:\033[1;34m~\033[0m$ ";
		vterm_input_write(t.vt,sample.data(),sample.size());
		assert(contents(t).find("aarch64")!=string::npos);
		t.master=dup(STDIN_FILENO);
		t.authenticated=true;
		tap("l");
		assert(a.hitX>=0 && a.preview.empty());
		a.release(0);
		assert(!a.expire(a.until-1));
		t.pending.clear();
		a.draw(view);
		SDL_SaveBMP(out,("shell-"+std::to_string(width)+".bmp").c_str());
		assert(a.expire(a.until) && a.hitX<0);
		tap("Ctrl"); tap("c"); tap("Up"); tap("Tab"); tap("Enter");
		assert(t.pending=="\003\033[A\t\r");
		tap("#+="); tap("|"); tap("ABC"); tap("Shift"); tap("_");
		assert(t.pending.substr(t.pending.size()-2)=="|_");
		for (int i=0; i<600; i++) vterm_input_write(t.vt,"line\r\n",6);
		assert(t.history.size()==500);
		tap("Older"); assert(t.offset==20); tap("Live"); assert(!t.offset);
		tap("Close"); tap("Cancel"); assert(!a.confirm && a.term);
		tap("Close"); tap("Disconnect"); assert(!a.term);
		assert(a.recent.remember("alex@studio"));
		assert(a.recent.remember("dev@192.168.1.20:2222"));
		a.press("Recent");
		a.draw(view);
		SDL_SaveBMP(out,("recent-"+std::to_string(width)+".bmp").c_str());
		tap("forget0"); tap("Cancel"); assert(a.recent.items.size()==2);
		tap("forget1"); tap("Remove"); assert(a.recent.items.size()==1);
		tap("New connection"); assert(!a.showRecent && a.address.empty());
	}
	SDL_FreeSurface(out);
}

int main(int argc,char **argv)
{
	Destination d;
	assert(d.parse("alice@host") && d.port=="22");
	assert(d.parse("a@[::1]:2222") && d.port=="2222" && d.host=="::1");
	for (auto s:{"","root","@host","u@","u@-x","u@a,b","u@host;id","u@h:0","u@h:65536","u@host:","u@h:-1","a@a@b"})
		assert(!d.parse(s));
	char path[]="/tmp/banana-ssh-test.XXXXXX";
	int fd=mkstemp(path);
	assert(fd>=0);
	close(fd);
	Recent rec(path);
	for (int i=0;i<12;i++) assert(rec.remember("alex@host"+std::to_string(i)));
	assert(rec.items.size()==10);
	assert(rec.remember("alex@HOST5:022"));
	assert(rec.items.front()=="alex@host5" && rec.items.size()==10);
	assert(!rec.remember("abc@bad;host"));
	assert(Recent(path).items==rec.items);
	assert(rec.forget(0) && Recent(path).items.size()==9);
	Recent readonly("/dev/null/ssh-recent");
	assert(!readonly.remember("test@lab") && readonly.items.empty());
	assert(Recent::canonical("user@[::1]:2222")=="user@[::1]:2222");
	unlink(path);
	assert(argc==3);
	assert(TTF_Init()==0);
	for (int w:{640,1024}) renderTest(argv[1],argv[2],w);
	TTF_Quit();
	puts("Address, touch, control keys, ANSI output and scrollback passed at both sizes.");
	if (const char *password=getenv("TEST_SSH_PASSWORD")) {
		App a(path);
		type(a,"tester@127.0.0.1:2222");
		assert(a.term);
		auto& t=*a.term;
		waitFor(a,"(y/n)");
		type(a,"y");
		waitFor(a,"assword:");
		assert(!t.authenticated && a.recent.items.empty());
		type(a,password);
		waitFor(a,"$ ");
		assert(t.authenticated && Recent(path).items==std::vector<string>{"tester@127.0.0.1:2222"});
		type(a,"stty size");
		waitFor(a,"25 80");
		assert(contents(t).find(password)==string::npos);
		type(a,"exit");
		for (int i=0; i<300 && t.master>=0; i++) { a.pump(); usleep(10000); }
		assert(t.master<0);
		a.press("Back");
		assert(a.showRecent);
		App next(path);
		assert(next.showRecent);
		next.press(next.recent.items.front());
		waitFor(next,"assword:");
		type(next,password);
		waitFor(next,"$ ");
		assert(next.recent.items.size()==1 && next.term->authenticated);
		unlink(path);
		puts("Recent hosts persisted, quick reconnect passed.");
		puts("Local SSH fingerprint prompt, password, interactive shell, PTY size and logout passed.");
	}
}
