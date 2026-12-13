#include "../../macosx/remaster-normal-picker.h"
#include <iomanip>
#include <iostream>

int main()
{
	char op; float x,y,z,dx,dy; int lockX,lockY,back;
	while (std::cin >> op >> x >> y >> z >> dx >> dy >> lockX >> lockY >> back)
	{
		std::array<float, 3> v{x,y,z};
		if (op=='t') v=RemasterNormalPickerTilt(x,y,z,dy,back);
		if (op=='a') v=RemasterNormalPickerAxisLock(x,y,dx,dy,lockX,lockY,back);
		const double length=std::hypot(std::hypot(double(v[0]),double(v[1])),double(v[2]));
		for(float c:v) std::cout<<std::setprecision(9)<<c<<' ';
		for(float c:v) std::cout<<std::lround((c/length*.5+.5)*255.)<<' ';
		std::cout<<'\n';
	}
}
