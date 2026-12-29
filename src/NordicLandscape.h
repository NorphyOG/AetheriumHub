#pragma once

void NordicLandscape(ImVec2 pos, float width, float height)
{
	auto* draw = smf::GetWindowDrawList();
	if (!draw || width < 100.0f || height < 40.0f) return;
	const float sx = width / 1000.0f;
	const float sy = height / 190.0f;
	const auto point = [=](float x, float y) { return ImVec2(pos.x + x * sx, pos.y + y * sy); };
	const auto ink = [](ImU32 rgb, ImU32 alpha = 255u) {
		return (alpha << 24) | ((rgb & 255u) << 16) | (rgb & 65280u) | (rgb >> 16);
	};
	const auto rect = [&](float x, float y, float x2, float y2, ImU32 color) {
		smf::DrawListAddRectFilled(draw, point(x,y), point(x2,y2), color);
	};
	const auto facet = [&](float x, float y, float u, float v, float a, float b, ImU32 color) {
		if ((u-x)*(b-y) < (v-y)*(a-x)) {
			std::swap(u,a);
			std::swap(v,b);
		}
		smf::DrawListAddTriangleFilled(draw, point(x,y), point(u,v), point(a,b), color);
	};
	unsigned seed = 116927u;
	const auto noise = [&]() {
		seed = 1664525u * seed + 1013904223u;
		return static_cast<float>(seed >> 16) / 65536.0f;
	};
	rect(0,0,1000,190,ink(0x0b1725));
	for (int i = 0; i < 64; ++i) {
		const float t = static_cast<float>(i) / 64.0f;
		const float y = t * 144.0f;
		rect(0,y,1000,y+2.6f,smf::ColorU32(0.048f+t*t*0.52f,0.102f+t*0.59f,0.19f+t*0.58f,1.0f));
	}
	for (int i = 0; i < 28; ++i) {
		const float t = static_cast<float>(i);
		facet(389,82+t,655,4+t*0.4f,850,14+t*0.25f,ink(0x74eddf,5));
		facet(574,66+t,880,19+t,1000,t,ink(0x92d8ff,3));
	}
	for (int i = 0; i < 52; ++i) {
		const float x = 340 + 655 * noise();
		const float y = 6 + 68 * noise();
		const auto p = point(x,y);
		const auto color = ink(0xebfaff, 70u + seed % 173u);
		if (i % 13 == 0) {
			smf::DrawListAddLine(draw,{p.x-3,p.y},{p.x+3,p.y},color,1.0f);
			smf::DrawListAddLine(draw,{p.x,p.y-4},{p.x,p.y+4},color,1.0f);
		} else {
			smf::DrawListAddCircleFilled(draw,p,0.6f+noise()*0.55f,color,6);
		}
	}
	const auto moon = point(813,51);
	const float radius = std::min(sy, sx * 1.65f);
	for (int i = 8; i > 0; --i) {
		smf::DrawListAddCircleFilled(draw,moon,radius*(19.0f+3.8f*static_cast<float>(i)),ink(0xd0f7ff,8),40);
	}
	smf::DrawListAddCircleFilled(draw,moon,radius*19.0f,ink(0xe4f6fb),40);
	smf::DrawListAddCircleFilled(draw,moon,radius*17.0f,ink(0xf9fcff),40);
	facet(729,69,857,57,899,60,ink(0xd0eaf8,102));
	facet(755,75,857,66,840,71,ink(0xf9fcff,94));
	const auto ridge = [&](float start, float end, float base, float amplitude, float floor, float step, ImU32 color) {
		float y = base;
		for (float x = start; x < end; ) {
			const float next = std::min(end,x + step * (0.45f + noise()));
			const float top = base + amplitude * (noise() - 0.5f);
			rect(x,std::max(y,top),next,floor,color);
			facet(x,y,next,top,y < top ? x : next,std::max(y,top)+1,color);
			x = next;
			y = top;
		}
	};
	ridge(245,1000,95,35,144,18,ink(0x6a92ab));
	ridge(245,1000,106,28,144,13,ink(0x476d89));
	const auto summit = [&](float x, float y, float w, float h, ImU32 rock, ImU32 face, ImU32 ice, ImU32 snow) {
		const auto plane = [&](float a, float b, float c, float d, float e, float f, ImU32 color) {
			facet(x+w*a,y+h*b,x+w*c,y+h*d,x+w*e,y+h*f,color);
		};
		plane(-1,1,0,0,1,1,rock);
		plane(-0.88f,1,-0.43f,0.32f,0.06f,0.79f,rock);
		plane(-0.75f,1,-0.22f,0.17f,-0.05f,0.51f,face);
		plane(-0.22f,0.17f,-0.14f,0.18f,-0.37f,0.53f,ice);
		plane(-0.43f,0.32f,-0.32f,0.41f,-0.48f,0.56f,ice);
		plane(-0.43f,0.32f,-0.5f,0.48f,-0.63f,0.64f,face);
		plane(0,0,-0.39f,0.69f,-0.25f,0.48f,face);
		plane(0,0,-0.13f,0.29f,-0.04f,0.22f,ice);
		plane(0,0,0.04f,0.27f,-0.2f,0.69f,face);
		plane(0,0,0.32f,0.26f,0.94f,1,ice);
		plane(0,0,0.04f,0.27f,0.62f,0.92f,ice);
		plane(0,0,0.32f,0.26f,0.25f,0.27f,snow);
		plane(0,0,0.14f,0.31f,0.08f,0.23f,snow);
		plane(0.13f,0.13f,0.32f,0.29f,0.43f,0.55f,snow);
		plane(0.04f,0.27f,0.12f,0.32f,0.37f,0.74f,face);
		plane(0.04f,0.27f,-0.02f,0.54f,0.09f,0.39f,snow);
		plane(0.18f,0.31f,0.27f,0.54f,0.54f,0.8f,face);
		plane(0.32f,0.26f,0.37f,0.44f,0.71f,0.82f,face);
		plane(-0.13f,0.78f,0.12f,0.46f,0.36f,0.95f,rock);
		plane(0.12f,0.46f,0.15f,0.62f,0.34f,0.88f,ice);
	};
	summit(522,64,160,79,ink(0x294965),ink(0x4c7394),ink(0x9ec2d6),ink(0xd3e6ee));
	summit(890,51,110,94,ink(0x30516c),ink(0x4b7493),ink(0x98bcd3),ink(0xd1e8f3));
	summit(679,26,202,117,ink(0x172d47),ink(0x355473),ink(0x90b6d2),ink(0xf1fbff));
	ridge(246,1000,124,17,144,20,ink(0x243e56));
	for (int i = 0; i < 12; ++i) {
		const float y = 103 + static_cast<float>(i)*3.5f;
		rect(246,y,1000,145,ink(0xbde7ef,16));
	}
	rect(246,144,1000,190,ink(0x335778));
	for (int i = 0; i < 45; ++i) {
		const float t = noise();
		const float x = 810 + (noise()-0.5f)*(32+174*t);
		const float y = 145 + t*40;
		rect(x,y,x+noise()*48,y+1,ink(0xbceaf4,120u-seed%91u));
	}
	const auto shore = [&](float start, float end, float left, float right, int count, ImU32 color) {
		facet(start,left,end,right,start,190,color);
		facet(start,190,end,right,end,190,color);
		for (int i = 0; i < count; ++i) {
			const float t = noise();
			const float x = start+(end-start)*t;
			const float y = left+(right-left)*t+2;
			const float h = (9 + noise()*42)*(right > left ? 1-t : t);
			const float w = h*0.16f;
			facet(x,y-h,x-w,y,x+w,y,color);
			if (h > 14) facet(x,y-h,x-w*0.8f,y-h*0.29f,x+w*0.8f,y-h*0.29f,color);
		}
	};
	shore(249,720,119,159,68,ink(0x172d41));
	shore(838,991,157,122,53,ink(0x152d42));
	shore(320,789,134,188,65,ink(0x0b1928));
	shore(891,991,188,133,34,ink(0x0b1928));
	rect(990,119,1000,190,ink(0x0b1928));
	rect(0,0,290,190,ink(0x0b1725));
	for (int i = 0; i < 80; ++i) {
		const float t = static_cast<float>(i)/80.0f;
		const float x = 290 + 4.5f*static_cast<float>(i);
		rect(x,0,x+4.5f,190,ink(0x0b1725,static_cast<ImU32>(255*(1-t*t*(3-2*t)))));
	}
}
