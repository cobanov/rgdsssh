// One local pty for Dropbear's prompts and the remote interactive shell.
#pragma once
#include <vterm.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <pty.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include <algorithm>
#include <cerrno>
#include <deque>
#include <string>
#include <vector>

struct Destination {
	std::string user, host, port;
	bool parse(const std::string& address)
	{
		const auto at = address.find('@');
		if (!at || at == std::string::npos || at > 64) return false;
		user = address.substr(0, at);
		host = address.substr(at + 1);
		if (host.empty() || user[0] == '-' || host[0] == '-') return false;
		const char *names = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_";
		if (user.find_first_not_of(names) != std::string::npos) return false;
		port = "22";
		if (host[0] == '[') {
			const auto end = host.find(']');
			if (end == std::string::npos) return false;
			if (end + 1 < host.size()) {
				if (host[end + 1] != ':') return false;
				port = host.substr(end + 2);
			}
			host = host.substr(1, end - 1);
			in6_addr ip;
			if (inet_pton(AF_INET6, host.c_str(), &ip) != 1) return false;
		} else {
			const auto colon = host.find(':');
			if (colon != std::string::npos) {
				port = host.substr(colon + 1);
				host.resize(colon);
			}
			if (host.empty() || host.size() > 253 || host.find_first_not_of(names) != std::string::npos) return false;
		}
		return !port.empty() && port.size() <= 5 && port.find_first_not_of("0123456789") == std::string::npos &&
			atoi(port.c_str()) > 0 && atoi(port.c_str()) <= 65535;
	}
};

struct Session {
	static constexpr int cols = 80, rows = 25;
	VTerm *vt = vterm_new(rows, cols);
	VTermScreen *screen = vterm_obtain_screen(vt);
	VTermScreenCallbacks callbacks{};
	std::deque<std::vector<VTermScreenCell>> history;
	int offset = 0;
	bool cursor = true, alternate = false, authenticated = false;
	pid_t pid = -1;
	int master = -1;
	std::string pending;

	Session()
	{
		vterm_set_utf8(vt, 1);
		vterm_screen_enable_altscreen(screen, 1);
		callbacks.settermprop = [](VTermProp p, VTermValue *v, void *data) {
			auto& t = *static_cast<Session*>(data);
			if (p == VTERM_PROP_CURSORVISIBLE) t.cursor = v->boolean;
			if (p == VTERM_PROP_ALTSCREEN) { t.alternate = v->boolean; t.offset = 0; }
			return 1;
		};
		callbacks.sb_pushline = [](int n, const VTermScreenCell *line, void *data) {
			auto& t = *static_cast<Session*>(data);
			t.history.emplace_back(line, line + n);
			if (t.history.size() > 500) t.history.pop_front();
			if (t.offset) t.offset = std::min(t.offset + 1, (int)t.history.size());
			return 1;
		};
		callbacks.sb_clear = [](void *data) {
			auto& t = *static_cast<Session*>(data);
			t.history.clear(); t.offset = 0;
			return 1;
		};
		vterm_screen_set_callbacks(screen, &callbacks, this);
		vterm_output_set_callback(vt, [](const char *s, size_t n, void *data) {
			auto& t = *static_cast<Session*>(data);
			if (t.pending.size() + n <= 8192) t.pending.append(s, n);
		}, this);
		vterm_state_set_bold_highbright(vterm_obtain_state(vt), 1);
		vterm_screen_reset(screen, 1);
		// Keep blue directory names readable on the dark terminal background.
		const unsigned palette[] = {
			0x000000, 0xff6c82, 0x64dea6, 0xf0ca72, 0x72aaff, 0xc298ff, 0x55cddc, 0xd0d9df,
			0x838c97, 0xff90a3, 0x74f7be, 0xffdd94, 0x94c4ff, 0xd8bcff, 0x78e8ed, 0xf0f4f7
		};
		for (int i=0; i<16; i++) {
			VTermColor color;
			vterm_color_rgb(&color, palette[i]>>16, palette[i]>>8, palette[i]);
			vterm_state_set_palette_color(vterm_obtain_state(vt), i, &color);
		}
	}
	Session(const Session&) = delete;
	~Session()
	{
		if (master >= 0) close(master);
		if (pid > 0) {
			kill(pid, SIGHUP);
			for (int i = 0; i < 20 && waitpid(pid, nullptr, WNOHANG) == 0; i++) usleep(10000);
			if (waitpid(pid, nullptr, WNOHANG) == 0) {
				kill(pid, SIGKILL);
				while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
			}
		}
		vterm_free(vt);
	}

	bool start(const Destination& d)
	{
		winsize size{rows, cols, 0, 0};
		pid = forkpty(&master, nullptr, nullptr, &size);
		if (pid == 0) {
			setenv("TERM", "xterm-256color", 1);
			unsetenv("SSH_ASKPASS");
			unsetenv("DROPBEAR_PASSWORD");
			execl(DBCLIENT, "dbclient", "-t", "-l", d.user.c_str(), "-p", d.port.c_str(), d.host.c_str(), (char*)nullptr);
			const char error[] = "Could not start dbclient.\r\n";
			write(STDERR_FILENO, error, sizeof(error)-1);
			_exit(127);
		}
		return pid > 0 && fcntl(master, F_SETFL, O_NONBLOCK) == 0;
	}

	// Limit work per frame so a command with endless output can still be interrupted.
	bool pump()
	{
		if (master < 0) return false;
		bool changed = false;
		// Dropbear switches its local tty to raw mode when the authenticated session channel opens
		// (cli-chansession.c). The password prompt turning echo off alone must never count as success.
		termios tty{};
		if (!authenticated && pid>0 && tcgetattr(master,&tty)==0 &&
			!(tty.c_lflag & (ISIG|ICANON|ECHO)) && !(tty.c_oflag & OPOST)) {
			authenticated=true;
			changed=true;
		}
		char buf[4096];
		for (int i = 0; i < 8; i++) {
			ssize_t n = read(master, buf, sizeof buf);
			if (n < 0 && (errno == EAGAIN || errno == EINTR)) break;
			if (n <= 0) {
				close(master); master = -1;
				changed = true;
				break;
			}
			vterm_input_write(vt, buf, n);
			changed = true;
		}
		if (changed) vterm_screen_flush_damage(screen);
		if (!pending.empty() && master >= 0) {
			ssize_t n = write(master, pending.data(), pending.size());
			if (n > 0) pending.erase(0, n);
		}
		return changed;
	}

	VTermScreenCell cell(int row, int col) const
	{
		if (row < offset) return history[history.size() - offset + row][col];
		VTermScreenCell c{};
		vterm_screen_get_cell(screen, {row-offset, col}, &c);
		return c;
	}
};
