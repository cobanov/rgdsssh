// The connection screen's pixel art, drawn once at its native resolution.
#pragma once
#include <SDL.h>
#include <algorithm>
#include <cmath>

inline SDL_Surface *skyline()
{
	auto *s=SDL_CreateRGBSurfaceWithFormat(0,320,146,32,SDL_PIXELFORMAT_RGB888);
	if (!s) return nullptr;
	auto rect=[&](int x,int y,int w,int h,Uint32 color) {
		SDL_Rect r{x,y,w,h};
		SDL_FillRect(s,&r,color);
	};
	unsigned seed=287;
	auto pick=[&](int n) { seed=1664525*seed+1013904223; return int((seed>>8)%n); };
	rect(0,0,320,146,0);
	for (int i=0;i<108;i++) {
		int x=pick(320), y=5+pick(100);
		if (x>84 && x<236 && y>18 && y<67) continue;
		rect(x,y,1,1,i%4 ? 0x214a48 : 0x609b8e);
	}
	for (SDL_Point p : {SDL_Point{48,35},{85,68},{253,22},{289,53},{195,72}}) {
		rect(p.x-1,p.y,3,1,0x45867c);
		rect(p.x,p.y-2,1,5,0x45867c);
		rect(p.x,p.y,1,1,0xd3fff3);
	}

	// A striped moon behind three ridges, with pines in the foreground.
	for (int y=-23;y<=23;y++) {
		if (y>=0 && y%5<=y/8) continue;
		int r=int(std::sqrt(23*23-y*y));
		rect(258-r,86+y,2*r+1,1,y<-7 ? 0xbbffdc : y<4 ? 0x65f2bf : 0x2ac997);
	}
	auto ridge=[&](const int (&heights)[17],Uint32 shade,Uint32 edge,bool trees) {
		int jitter=0;
		for (int x=0;x<320;x++) {
			int a=heights[x/20], b=heights[x/20+1];
			if (x%2==0) jitter=std::clamp(jitter+pick(3)-1,-2,2);
			int y=a+(b-a)*(x%20)/20+jitter;
			rect(x,y,1,146-y,shade);
			if (b<a) rect(x,y,1,1+pick(3),edge);
			if (!trees || pick(5)) continue;
			int h=4+pick(9)+std::max(0,std::abs(x-160)-100)/3;
			for (int i=0;i<h;i++) {
				int w=(i*2/3+i%4)/4;
				rect(x-w,y-h+i,2*w+1,1,shade);
			}
		}
	};
	ridge({84,91,78,94,88,100,91,102,95,85,96,90,98,89,75,92,82},0x125751,0x339384,false);
	ridge({86,97,104,96,109,112,105,116,110,104,101,113,106,99,103,92,85},0x092f32,0x105055,true);
	ridge({104,111,118,121,130,127,138,143,141,135,128,130,122,120,113,105,98},0x000000,0x000000,true);

	// Four-pixel blocks keep the mark sharp at either panel size.
	const char *logo[]={
		"##             #####   #####  ##   ##",
		" ##           ##   ## ##   ## ##   ##",
		"  ##          ##      ##      ##   ##",
		"   ##          #####   #####  #######",
		"  ##               ##      ## ##   ##",
		" ##           ##   ## ##   ## ##   ##",
		"##    ######   #####   #####  ##   ##"
	};
	for (int y=0;y<7;y++) for (int x=0;logo[y][x];x++)
		if (logo[y][x]=='#') {
			rect(86+4*x,29+4*y,4,6,x<13 ? 0x157e67 : 0x59857d);
			rect(86+4*x,29+4*y,4,4,x<13 ? 0x5ce6bd : 0xe4fff6);
		}
	return s;
}
