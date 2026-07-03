/***********************************************************************
SandSculptTool - Tool class to raise or excavate virtual sand with a
pointing device (mouse): applies a Gaussian brush to a persistent
offset layer that is added to every filtered depth frame, so the whole
pipeline (color map, contours, water simulation, crust field, creature
navigation) reacts exactly as if the physical sand had been moved.
Intended for the synthetic-stream mode, but works on live data too.
Copyright (c) 2026.

This file is part of the Augmented Reality Sandbox (SARndbox).

The Augmented Reality Sandbox is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the
License, or (at your option) any later version.

The Augmented Reality Sandbox is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.

You should have received a copy of the GNU General Public License along
with the Augmented Reality Sandbox; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307 USA
***********************************************************************/

#ifndef SANDSCULPTTOOL_INCLUDED
#define SANDSCULPTTOOL_INCLUDED

#include <Vrui/Tool.h>
#include <Vrui/GenericToolFactory.h>
#include <Vrui/Application.h>

/* Forward declarations: */
class Sandbox;
class SandSculptTool;
typedef Vrui::GenericToolFactory<SandSculptTool> SandSculptToolFactory;

class SandSculptTool:public Vrui::Tool,public Vrui::Application::Tool<Sandbox>
	{
	friend class Vrui::GenericToolFactory<SandSculptTool>;

	/* Elements: */
	private:
	static SandSculptToolFactory* factory; // Pointer to the factory object for this class
	bool raising; // True while the "raise sand" button is pressed
	bool digging; // True while the "excavate" button is pressed

	/* Constructors and destructors: */
	public:
	static SandSculptToolFactory* initClass(Vrui::ToolManager& toolManager);
	SandSculptTool(const Vrui::ToolFactory* factory,const Vrui::ToolInputAssignment& inputAssignment);
	virtual ~SandSculptTool(void);

	/* Methods from class Vrui::Tool: */
	virtual const Vrui::ToolFactory* getFactory(void) const;
	virtual void buttonCallback(int buttonSlotIndex,Vrui::InputDevice::ButtonCallbackData* cbData);
	virtual void frame(void);
	};

#endif
