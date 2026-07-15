#pragma once

#include <GL/gl.h>

namespace Images {
class BaseImage
	{
	public:
	void glTexImage2D(GLenum,int,GLenum,bool) const {}
	};
}
