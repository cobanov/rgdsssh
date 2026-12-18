// One validated destination per line. No terminal output or authentication data.
#pragma once
#include "session.h"
#include <cstdio>
#include <fstream>
#include <sys/stat.h>

struct Recent {
	static constexpr size_t limit = 10;
	std::string path;
	std::vector<std::string> items;

	static std::string canonical(const std::string& input)
	{
		Destination d;
		if (input.size()>324 || !d.parse(input)) return {};
		for (auto& c:d.host) if (c>='A' && c<='Z') c+='a'-'A';
		auto host=d.host.find(':')==std::string::npos ? d.host : "["+d.host+"]";
		return d.user+"@"+host+(atoi(d.port.c_str())==22 ? "" : ":"+std::to_string(atoi(d.port.c_str())));
	}

	explicit Recent(const std::string& file) : path(file)
	{
		if (path.empty()) return;
		std::ifstream in(path);
		char line[326];
		while (items.size()<limit && in.getline(line,sizeof line)) {
			auto addr=canonical(line);
			if (!addr.empty() && std::find(items.begin(),items.end(),addr)==items.end()) items.push_back(addr);
		}
	}

	bool save() const
	{
		if (path.empty()) return true;
		auto tmp=path+".XXXXXX";
		int fd=mkstemp(tmp.data());
		if (fd<0) return false;
		bool ok=true;
		for (auto& s:items)
			if (dprintf(fd,"%s\n",s.c_str())!=int(s.size()+1)) ok=false;
		if (fsync(fd)!=0) ok=false;
		if (close(fd)!=0) ok=false;
		if (ok && rename(tmp.c_str(),path.c_str())==0) return true;
		unlink(tmp.c_str());
		return false;
	}

	bool remember(const std::string& input)
	{
		auto addr=canonical(input);
		if (addr.empty()) return false;
		auto before=items;
		items.erase(std::remove(items.begin(),items.end(),addr),items.end());
		items.insert(items.begin(),addr);
		if (items.size()>limit) items.pop_back();
		if (save()) return true;
		items.swap(before);
		return false;
	}

	bool forget(size_t i)
	{
		if (i>=items.size()) return false;
		auto before=items;
		items.erase(items.begin()+i);
		if (save()) return true;
		items.swap(before);
		return false;
	}
};
