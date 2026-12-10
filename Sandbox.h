/***********************************************************************
Sandbox - Vrui application to drive an augmented reality sandbox.
Copyright (c) 2012-2025 Oliver Kreylos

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

#ifndef SANDBOX_INCLUDED
#define SANDBOX_INCLUDED

#include <string>
#include <Threads/Mutex.h>
#include <Threads/TripleBuffer.h>
#include <Math/Interval.h>
#include <Geometry/Box.h>
#include <Geometry/Ray.h>
#include <Geometry/Rotation.h>
#include <Geometry/OrthonormalTransformation.h>
#include <Geometry/ProjectiveTransformation.h>
#include <GL/gl.h>
#include <GL/GLColorMap.h>
#include <GL/GLMaterial.h>
#include <GL/GLObject.h>
#include <GL/GLGeometryVertex.h>
#include <GLMotif/ToggleButton.h>
#include <GLMotif/RadioBox.h>
#include <GLMotif/TextFieldSlider.h>
#include <GLMotif/FileSelectionHelper.h>
#include <Vrui/Tool.h>
#include <Vrui/GenericToolFactory.h>
#include <Vrui/TransparentObject.h>
#include <Vrui/Application.h>
#include <Kinect/FrameBuffer.h>
#include <Kinect/FrameSource.h>

#include "Types.h"
#include "EggTriggers.h"

/* Forward declarations: */
namespace Misc {
template <class ParameterParam>
class FunctionCall;
}
class GLContextData;
namespace GLMotif {
class PopupMenu;
class PopupWindow;
class TextField;
}
namespace Vrui {
class Lightsource;
}
namespace Kinect {
class Camera;
}
class GLFont;
class GLLabel;
class FrameFilter;
class DepthImageRenderer;
class ElevationColorMap;
class SurfaceRenderer;
class WaterTable2;
class PropertyGridCreator;
class CrustField;
class ReactionField;
class PhysarumField;
class ShadertoyAdapter;
class NavField;
class AbyssGame;
class AbyssSpriteAtlas;
class HandExtractor;
typedef Misc::FunctionCall<GLContextData&> AddWaterFunction;
namespace FistBump {
struct BumpEvent;
class HandTracker;
class FistBumpDetector;
class ShockwaveManager;
}
class RemoteServer;
class WaterRenderer;

class Sandbox:public Vrui::Application,public GLObject
	{
	/* Embedded classes: */
	private:
	typedef Geometry::Box<Scalar,3> Box; // Type for bounding boxes
	typedef Geometry::OrthonormalTransformation<Scalar,3> ONTransform; // Type for rigid body transformations
	typedef Kinect::FrameSource::DepthCorrection::PixelCorrection PixelDepthCorrection; // Type for per-pixel depth correction factors
	
	struct DataItem:public GLObject::DataItem
		{
		/* Elements: */
		public:
		double waterTableTime; // Simulation time stamp of the water table in this OpenGL context
		
		/* Constructors and destructors: */
		DataItem(void);
		virtual ~DataItem(void);
		};
	
	struct GridRequest // Structure representing a request to read back bathymetry and/or water level grids from the GPU
		{
		/* Embedded classes: */
		public:
		typedef void (*CallbackFunction)(GLfloat*,GLfloat*,GLfloat*,void*); // Type for callback functions
		
		struct Request // Structure holding a request's parameters
			{
			/* Elements: */
			public:
			GLfloat* bathymetryBuffer; // Pointer to a buffer to hold the requested bathymetry grid if requested
			GLfloat* waterLevelBuffer; // Pointer to a buffer to hold the requested water level grid if requested
			GLfloat* snowHeightBuffer; // Pointer to a buffer to hold the requested snow height grid if requested
			CallbackFunction callback; // Function to call when the grid(s) has/have been read back
			void* callbackData; // Additional data element to pass to callback function
			
			/* Constructors and destructors: */
			Request(void) // Creates an inactive request
				:bathymetryBuffer(0),waterLevelBuffer(0),snowHeightBuffer(0),
				 callback(0),callbackData(0)
				{
				}
			
			/* Methods: */
			bool isActive(void) const // Returns true if there is a pending request
				{
				return callback!=0;
				}
			void complete(void) // Calls the read-back callback
				{
				(*callback)(bathymetryBuffer,waterLevelBuffer,snowHeightBuffer,callbackData);
				}
			};
		
		/* Elements: */
		Threads::Mutex mutex; // Mutex serializing access to the request structure
		Request currentRequest; // The currently pending grid request
		
		/* Constructors and destructors: */
		GridRequest(void) // Creates an inactive grid request
			{
			}
		
		/* Methods: */
		bool requestGrids(GLfloat* newBathymetryBuffer,GLfloat* newWaterLevelBuffer,GLfloat* newSnowHeightBuffer,CallbackFunction newCallback,void* newCallbackData) // Requests a grid read-back; returns true if request has been granted
			{
			Threads::Mutex::Lock lock(mutex);
			if(currentRequest.callback==0)
				{
				currentRequest.bathymetryBuffer=newBathymetryBuffer;
				currentRequest.waterLevelBuffer=newWaterLevelBuffer;
				currentRequest.snowHeightBuffer=newSnowHeightBuffer;
				currentRequest.callback=newCallback;
				currentRequest.callbackData=newCallbackData;
				return true;
				}
			else
				return false;
			}
		Request getRequest(void) // Returns the current grid request and deactivates it
			{
			Threads::Mutex::Lock lock(mutex);
			Request result=currentRequest;
			currentRequest.callback=0;
			return result;
			}
		};
	
	struct RenderSettings // Structure to hold per-window rendering settings
		{
		/* Elements: */
		public:
		bool fixProjectorView; // Flag whether to allow viewpoint navigation or always render from the projector's point of view
		PTransform projectorTransform; // The calibrated projector transformation matrix for fixed-projection rendering
		bool projectorTransformValid; // Flag whether the projector transformation is valid
		bool hillshade; // Flag whether to use augmented reality hill shading
		GLMaterial surfaceMaterial; // Material properties to render the surface in hill shading mode
		ElevationColorMap* elevationColorMap; // Pointer to an elevation color map
		bool useContourLines; // Flag whether to draw elevation contour lines
		GLfloat contourLineSpacing; // Spacing between adjacent contour lines in cm
		bool renderWaterSurface; // Flag whether to render the water surface as a geometric surface
		GLfloat waterOpacity; // Opacity factor for water when rendered as texture
		SurfaceRenderer* surfaceRenderer; // Surface rendering object for this window
		WaterRenderer* waterRenderer; // A renderer to render the water surface as geometry
		
		/* Constructors and destructors: */
		RenderSettings(void); // Creates default rendering settings
		RenderSettings(const RenderSettings& source); // Copy constructor
		~RenderSettings(void); // Destroys rendering settings
		
		/* Methods: */
		void loadProjectorTransform(const char* projectorTransformName); // Loads a projector transformation from the given file
		void loadHeightMap(const char* heightMapName); // Loads the selected height map
		};
	
	friend class GlobalWaterTool;
	friend class LocalWaterTool;
	friend class RemoteServer;
	friend class SandSculptTool;
	
	/* Elements: */
	private:
	RemoteServer* remoteServer; // A server to stream bathymetry and water level grids to remote clients
	Kinect::FrameSource* camera; // The Kinect camera device
	Size frameSize; // Width and height of the camera's depth frames
	PixelDepthCorrection* pixelDepthCorrection; // Buffer of per-pixel depth correction coefficients
	Kinect::FrameSource::IntrinsicParameters cameraIps; // Intrinsic parameters of the Kinect camera
	Math::Interval<double> elevationRange; // Range of valid elevations for topography relative to base plane
	FrameFilter* frameFilter; // Processing object to filter raw depth frames from the Kinect camera
	bool pauseUpdates; // Pauses updates of the topography
	Threads::TripleBuffer<Kinect::FrameBuffer> filteredFrames; // Triple buffer for incoming filtered depth frames
	/* Sand sculpting (mouse terrain editing): a persistent per-pixel offset layer, in raw
	   depth units, added to every filtered frame before it reaches the depth image renderer,
	   so all consumers (rendering, water, crust, creature navigation) see sculpted terrain: */
	PTransform sculptDepthProjectionInv; // Inverse of the (scaled) depth projection: camera space -> depth-image space
	Plane sculptBasePlane; // The sandbox base plane (camera space, scaled), for brush ray intersection
	std::vector<float> sculptOffsets; // Per-pixel raw-depth offsets (0 = untouched)
	Kinect::FrameBuffer sculptBaseFrame; // Most recent filtered frame (pre-sculpt)
	Kinect::FrameBuffer sculptScratch; // Scratch frame = base + offsets, handed to the depth image renderer
	bool sculptHaveFrame; // True once a filtered frame has arrived
	bool sculptScratchValid; // True once the scratch frame buffer is allocated
	bool sculptNonZero; // True while any sculpt offset is non-zero
	unsigned int sculptVersion,sculptAppliedVersion; // Brush bumps the version; frame() applies lazily
	double sculptRawPerWorld; // Raw depth units per world unit of elevation (probed at the box center)
	double sculptPxPerWorld; // Depth-image pixels per world unit along the base plane
	double sculptOffsetLimit; // Clamp for accumulated offsets (raw units)
	float sculptMinPlane[4],sculptMaxPlane[4]; // Valid raw-depth interval planes in depth-image space (mirror FrameFilter's)
	double sandBrushRadius; // Sculpt brush radius (world units after scaling)
	double sandBrushRate; // Sculpt rate (world elevation units per second)
	DepthImageRenderer* depthImageRenderer; // Object managing the current filtered depth image
	ONTransform boxTransform; // Transformation from camera space to baseplane space (x along long sandbox axis, z up)
	Scalar boxSize; // Radius of sphere around sandbox area
	Box bbox; // Bounding box around all potential surfaces
	GLfloat worldLabelAnchor[3]; // Top-right anchor (margins applied) and base-plane height of the world-name overlay, in baseplane space
	GLFont* worldLabelFont; // Font for the world-name overlay; null if it failed to load
	GLLabel* worldLabel; // World-name overlay shown after a world switch; null if the font failed to load
	double worldLabelEndTime; // Application time at which the world-name overlay expires; <=0 = hidden
	int worldLabelPaletteIndex; // Current palette index of the overlay's high-contrast color cycle
	WaterTable2* waterTable; // Water flow simulation object
	double waterSpeed; // Relative speed of water flow simulation
	unsigned int waterMaxSteps; // Maximum number of water simulation steps per frame
	GLfloat rainStrength; // Amount of water deposited by rain tools and objects on each water simulation step
	GLfloat globalWaterAddRate; // Fixed fill rate (cm/s) for the GlobalWaterTool's Rain button (independent of per-world rainStrength/waterSpeed)
	GLfloat globalWaterDrainRate; // Fixed drain rate (cm/s) for the GlobalWaterTool's Dry button
	PropertyGridCreator* propertyGridCreator; // Object to create water simulation property grids from color camera images
	CrustField* crustField; // Bioluminescent crust bloom ("sparkling crustaceans") overlay; NULL if water simulation is off
	double crustCmScale; // Scale factor from cm to world units for crust control-pipe commands (matches the sandbox scale factor)
	ReactionField* reactionField; // Gray-Scott reaction-diffusion overlay; NULL if water simulation is off
	PhysarumField* physarumField; // Physarum living-network overlay; NULL if water simulation is off
	ShadertoyAdapter* shadertoyAdapter; // Shadertoy-style offscreen overlay adapter; NULL if water simulation is off
	int physarumPresetIndex; // Current Physarum look preset (-1 = none applied); cycled by the physarumPreset pipe command
	double physarumReadbackInterval; // Seconds between throttled elevation/water-level readbacks (cfg physarumWaterReadbackInterval); read once in the constructor, used every frame in frame()
	double physarumSenseWeight; // Signed CPU steering weight for reaction V snapshot sensing
	double physarumNodeDepthThreshold; // Elevation threshold for basin detection, already cm*sf-scaled to world units at construction time (raw cfg value is physarumNodeDepthThreshold-cm, local-only in the constructor)
	double physarumNodeWaterAmplify; // Dimensionless node-strength water multiplier (cfg physarumNodeWaterAmplify; no unit scaling needed)
	double physarumNextNodeScanTime; // Wall-clock time of the next basin re-scan (frame()-side throttle, separate from the GL-side readback throttle)
	double physarumCrustSuppress; // Crust->slime suppression strength (cfg physarumCrustSuppress)
	double rdCmScale; // Scale factor from cm to world units for reaction control-pipe commands
	bool rdAutoSeed; // Whether to auto-seed the reaction field at startup and at a slow ambient interval (keeps an unattended loop alive)
	double rdAutoSeedIntervalSec; // Seconds between ambient reaction seeds (0 or less disables the periodic reseed)
	double rdLastAutoSeedTime; // Application time (s) at which the last ambient reaction seed was dropped; <0 = not yet primed
	NavField* navField; // Whale-vs-kraken navigation field; NULL if the abyss game is disabled
	AbyssGame* abyssGame; // Whale-vs-kraken game state; NULL if the abyss game is disabled
	bool abyssEnabled; // Whether the abyss game overlay is currently active (toggled via control pipe)
	double abyssSeaLevel; // Virtual sea level for whale navigability (world units)
	double abyssWhaleDraft; // Whale draft below sea level (world units)
	GLfloat abyssCreatureSize; // Creature render scale (water-grid cells per body unit)
	AbyssSpriteAtlas* abyssSpriteAtlas; // Sprite atlas (bitmap flipbook) for the abyss creatures; NULL if the abyss game is disabled
	bool abyssSpritesEnabled; // Whether the sprite (bitmap flipbook) creature path is active (default ON; toggled via "abyssSprites on|off")
	float abyssSprPhase[7]; // Per-creature sprite clip phase in frames (indexed by AbyssGame creature index; maxCreatures=7)
	int abyssSprLastClip[7]; // Per-creature last sprite clip id (-1 = none), to reset phase on a state/clip change
	float abyssSprRollWait[7]; // Whale display-roll: seconds until the next lazy teeth-baring roll (calm states only)
	float abyssSprRollLeft[7]; // Whale display-roll: seconds remaining in the current roll (0 = not rolling)
	float abyssFishSprPhase[24]; // Per-ambient-fish sprite clip phase in frames (indexed by AbyssGame fish index)
	// Beach turtle (purely visual): swims the shallows, periodically hauls out
	// onto dry sand to rest, then returns to the water. Rides a synthetic
	// ambient-fish slot flagged darkness-gate-exempt so it stays visible ashore.
	struct AbyssTurtleState
		{
		float x,y;       // nav-grid coordinates
		float heading;   // radians
		float phase;     // sprite clip phase (frozen while resting)
		int   mode;      // 0 = swim, 1 = seeking shore, 2 = resting
		double timer;    // seconds until the next mode change
		double seekGuard;// abort seek if no shore found in time
		};
	bool abyssTurtleInit;
	AbyssTurtleState abyssTurtle;

	// Self-contained circling-gull shadow state (purely visual: no water/terrain interaction, never adds water):
	struct AbyssGullState
		{
		float cx,cy; // Wander-center of the orbit (water-grid cells)
		float radius; // Orbit radius (water-grid cells)
		float theta; // Current orbit angle (radians)
		float omega; // Orbit angular speed (rad/s)
		float centerRadius; // Slow wander radius of the orbit center (water-grid cells)
		float centerTheta; // Current center-wander angle (radians)
		float centerOmega; // Center-wander angular speed (rad/s)
		float scale; // Gull sprite scale (water-grid cells)
		float sprPhase; // Gull sprite clip phase in frames
		};
	bool abyssGullsInit; // Whether the 3 gull orbits have been seeded
	AbyssGullState abyssGulls[3]; // The 3 circling gulls
	std::string worldNextCommand; // Shell command run by the "Next World" key event (empty disables)
	std::string worldPrevCommand; // Shell command run by the "Previous World" key event (empty disables)
	bool worldAutoCycle; // Whether to automatically rotate to the next world on a timer
	double worldCycleIntervalSec; // Seconds between automatic world switches (<=0 disables)
	double lastWorldCycleTime; // Application time of the last (manual or automatic) world switch
	bool worldCycleClockInitialized; // Whether lastWorldCycleTime has been primed from application time in the first frame()
	float worldColorCycleMaxSpeed; // Upper clamp for scripted colorCycle start speed
	float worldColorCycleDecaySec; // Default color-cycle decay duration when a world script omits it
	bool kbCycleOn; // Shadow state: whether keyboard-controlled color cycling is on
	float kbCycleSpeed; // Shadow state: current keyboard-controlled color cycle speed
	GLfloat* abyssBathymetry; // CPU copy of the bathymetry grid ((w-1)x(h-1), vertex-centered) for the nav field
	volatile bool abyssBathymetryReady; // Set by the grid read-back callback when abyssBathymetry holds fresh data
	bool abyssBathymetryValid; // True once at least one abyss bathymetry read-back has completed
	bool abyssBathymetryPending; // True while a grid read-back request is in flight
	double abyssNextTerrainTime; // Next application time to request a terrain read-back
	/* RD terrain-change response: previous bathymetry snapshot; where a cell's
	   height changes past rdDisturbThreshold (cm) the RD is reseeded. */
	GLfloat* rdPrevBathymetry;
	int rdPrevBathySize;
	double rdDisturbThreshold;
	bool rdTerrainAdapt; // false = never reseed the RD on terrain changes
	bool rdSquidWorm; // false = the RD never grows a worm toward a squid or grabs it
	float rdWipeRadius; // RD grid cells cleared by a shockwave/catch wipe
	int rdSquidTargetIndex; // Current squid receiving the RD worm-growth attractor; -1 = none
	double rdSquidTargetTime; // Seconds that the RD worm has continuously targeted that squid
	GLfloat rdSquidFocusX,rdSquidFocusY; // Lagging RD worm focus in water-grid cells
	GLfloat rdSquidAnchorX,rdSquidAnchorY; // Land elevation source for the current RD worm
	bool rdSquidAnchorValid; // True if the current RD worm has a usable land source
	GLfloat rdSquidGrowthStrength; // 0..1 strength of the squid-local growth pocket
	void rdWipeAtWorld(double wx,double wy); // Wipe the RD pattern at a world-space (elevation-map xy) position
	bool shadertoyWorldToToyPixels(double wx,double wy,GLfloat& tx,GLfloat& ty) const; // Maps world xy into Shadertoy output pixels
	void noteShadertoyFistBump(const FistBump::BumpEvent& event) const; // Updates Shadertoy iMouse for accepted fist/wave events
	void updateShadertoyMouseFromInputs(void) const; // Populates Shadertoy iMouse from the configured live input mode
	void updateHeartsTrigger(double now); // Detects the four-fists-center celebration gesture
	void fireHeartsPayoff(double wx,double wy,double now); // Starts the Hearts Shadertoy payoff at a world-space position
	void restoreHeartsPayoff(double now); // Restores the cached Shadertoy state after the Hearts payoff expires
	static void abyssReadBackCallback(GLfloat* bathymetryBuffer,GLfloat* waterLevelBuffer,GLfloat* snowHeightBuffer,void* userData); // Called when the abyss terrain grid has been read back
	static void physarumReadBackCallback(GLfloat* bathymetryBuffer,GLfloat* waterLevelBuffer,GLfloat* snowHeightBuffer,void* userData);
	static void eggReadBackCallback(GLfloat* bathymetryBuffer,GLfloat* waterLevelBuffer,GLfloat* snowHeightBuffer,void* userData); // Flags eggGridsFresh once the egg grids have been read back (mirrors physarumReadBackCallback)
	HandExtractor* handExtractor; // Object to detect splayed hands above the sand surface to make rain
	const AddWaterFunction* addWaterFunction; // Render function registered with the water table
	bool addWaterFunctionRegistered; // Flag if the water adding function is currently registered with the water table
	FistBump::HandTracker* handTracker; // Assigns identities+velocities to extracted hands
	FistBump::FistBumpDetector* fistBumpDetector; // Recognizes fistbumps from tracked hands
	FistBump::ShockwaveManager* shockwaveManager; // Pool of active energy-wave shockwaves
	const AddWaterFunction* addShockwaveWaterFunction; // Water-pulse render function for shockwaves
	const AddWaterFunction* addGlobalWaterFunction; // Full-domain faucet/drain render function
	bool fistBumpEnabled; // Whether the fistbump energy-wave feature is active
	bool handHalosEnabled; // Whether tracked hands get glowing halo rings (uses spare shockwave slots)
	bool heartsEnabled; // Whether the four-fists-center Hearts Shadertoy celebration is active
	int heartsMinFists; // Minimum qualifying fist tracks required for the Hearts trigger
	double heartsFistConfidence; // Minimum fist confidence for a track to qualify
	double heartsGroupRadius; // Max distance from every qualifying fist to the group centroid (world units)
	double heartsCenterRadius; // Max distance from the group centroid to the water-domain center (world units)
	double heartsHoldSec; // Seconds the group condition must hold before firing
	double heartsCooldownSec; // Seconds between automatic Hearts payoffs
	double heartsDurationSec; // Seconds before restoring the previous Shadertoy state
	float heartsOpacity; // Shadertoy opacity applied while Hearts is active
	double heartsHoldStartTime; // First frame time of the current qualifying hold; <0 means inactive
	double heartsLastFireTime; // Last automatic Hearts trigger time
	double heartsRestoreTime; // Deadline for restoring cached Shadertoy state; <=0 means inactive
	bool heartsSavedEnabled; // Cached Shadertoy enabled state before Hearts payoff
	float heartsSavedOpacity; // Cached Shadertoy opacity before Hearts payoff
	std::string heartsSavedShaderName; // Cached Shadertoy shader before Hearts payoff
	bool heartsMouseValid; // True while a Hearts payoff owns the Shadertoy iMouse origin
	GLfloat heartsMouseX,heartsMouseY; // Cached Hearts payoff origin in Shadertoy pixels
	GLfloat waveRingWidth; // Cached shockwave ring half-width for the shader/water push
	GLfloat waveWaterStrength; // Decoupled, sf-scaled water-injection strength for shockwave rings
	GLfloat globalWaterRate; // Persistent global add/remove rate for the addWater faucet/drain command
	GLfloat shockwaveBasePlaneVec4[4]; // Normalized base plane (nx,ny,nz,-offset) for in-plane ring distance
	mutable GridRequest gridRequest; // Structure holding pending grid read-back requests
	mutable GridRequest physarumGridRequest; // Separate throttled grid-readback request for the Physarum overlay (own instance - GridRequest holds one in-flight request at a time)
	GLfloat* physarumBathymetry; // CPU copy of the bathymetry grid ((w-1)x(h-1), vertex-centered), for Physarum's elevation gating
	GLfloat* physarumWaterLevel; // CPU copy of the water level grid (wxh, cell-centered) - this is the raw water SURFACE height (bathymetry+depth), as read back from the R channel; do not consume directly, see physarumWaterDepth
	GLfloat* physarumWaterDepth; // Derived wxh, cell-centered water DEPTH grid (physarumWaterLevel minus the interpolated bathymetry at each cell), recomputed once per readback in display(); this is what Physarum's wet-block test and node water-amplification actually consume
	GLfloat* crustBloomCPU; // w*h CPU copy of crust bloom, for crust->slime suppression
	bool physarumBathymetryReady; // Set true by physarumReadBackCallback once both buffers hold valid data
	double physarumNextReadbackTime; // Wall-clock time of the next throttled readback request
	mutable bool physarumTerrainChanged; // True for the one step() following a fresh Physarum readback, so Sim can rebuild its cached walkability mask only when terrain actually changed; mutable because display() (const) is where a fresh readback is detected and this flag gets set
	mutable double crustBloomNextReadTime; // Wall-clock time of the next throttled crust bloom readback
	mutable bool crustBloomReady; // True once crustBloomCPU holds valid data
	bool physarumTexStale,physarumUpload; // Slime texture changed while disabled (toggle/clear); upload it in display() this frame
	/* Easter-egg trigger watcher (pure-logic engine in EggTriggers.h; real visual payoffs -
	   waterless shockwave ring, crust ember band, reaction-diffusion seeds, slow color-cycle,
	   kraken cameo - all auto-reverting on a cached-state timer; no path ever adds water): */
	Eggs::EggEngine* eggEngine; // Egg trigger engine; null when disabled or the water simulation is off
	double eggScanInterval; // Seconds between throttled egg readback/evaluations
	mutable GridRequest eggGridRequest; // One-in-flight readback for the egg grids (own instance, like physarumGridRequest)
	GLfloat* eggBathymetry; // CPU copy of the bathymetry grid ((w-1)x(h-1), vertex-centered) for the egg predicates
	GLfloat* eggWaterLevel; // CPU copy of the water level grid (wxh, cell-centered) - raw water SURFACE height (bathymetry+depth); do not consume directly, see eggWaterDepth
	GLfloat* eggWaterDepth; // Derived wxh, cell-centered water DEPTH grid (eggWaterLevel minus the interpolated bathymetry), recomputed once per readback in display(); consumed by the Lagoon predicate
	double eggNextScanTime; // Wall-clock time of the next throttled egg readback request
	bool eggGridsFresh; // Set true by eggReadBackCallback when a completed readback awaits evaluation; cleared in frame() after evaluating
	void dispatchEggPayoff(const Eggs::EggEvent& event); // Fire an egg's visual payoff (real payoffs with cached-state reverts)
	/* Egg-payoff revert/schedule state. All *Time members use 0.0 = inactive; reverts
	   restore CACHED live values (below), never hardcoded defaults. Only ever written
	   when eggEngine!=0 (dispatchEggPayoff/frame() are guarded on it), so the frame()
	   pulse scheduler can never run without an engine: */
	double eggVolcanoRevertTime; // Wall-clock time to restore the crust band after a Volcano payoff (0.0=inactive)
	double eggFlatRevertTime; // Wall-clock time to restore color cycling after a Flat payoff (0.0=inactive)
	double eggKrakenDespawnTime; // Wall-clock time to end the DeepDig kraken cameo (0.0=inactive)
	double eggPulseNextTime; // Wall-clock time of the next TwinPeaks alternating pulse
	int eggPulseCount; // Remaining TwinPeaks pulses (0=inactive)
	float eggPulseAx,eggPulseAy; // TwinPeaks peak-A elev-grid cell coords for the pulse schedule
	float eggPulseBx,eggPulseBy; // TwinPeaks peak-B elev-grid cell coords for the pulse schedule
	float lastCrustBandCenter,lastCrustBandWidth; // Cached live crust band (world units) a Volcano payoff reverts to
	bool lastColorCycleOn; float lastColorCycleSpeed; // Cached live color-cycling state (last colorCycle command) a Flat payoff reverts to
	bool lastColorCycleOnBeforeEgg; float lastColorCycleSpeedBeforeEgg; // Snapshot of the above taken when a Flat payoff starts forced cycling
	int eggPrevWhaleCount; // LIVE whale count cached when the DeepDig kraken cameo starts; restored (with 0 krakens) at despawn so the cameo never clobbers user-spawned whales
	std::vector<RenderSettings> renderSettings; // List of per-window rendering settings
	Vrui::Lightsource* sun; // An external fixed light source
	GLMotif::PopupMenu* mainMenu;
	GLMotif::ToggleButton* pauseUpdatesToggle;
	GLMotif::FileSelectionHelper gridPropertyFileHelper; // Helper object to load/save grid property from/to files
	GLMotif::PopupWindow* waterControlDialog;
	GLMotif::TextFieldSlider* snowLineSlider;
	GLMotif::TextFieldSlider* snowMeltSlider;
	GLMotif::TextFieldSlider* waterSpeedSlider;
	GLMotif::TextFieldSlider* waterMaxStepsSlider;
	GLMotif::TextField* frameRateTextField;
	GLMotif::RadioBox* waterModeRadioBox;
	GLMotif::TextFieldSlider* waterAttenuationSlider;
	GLMotif::TextFieldSlider* waterRoughnessSlider;
	GLMotif::TextFieldSlider* waterAbsorptionSlider;
	int controlPipeFd; // File descriptor of an optional named pipe to send control commands to a running AR Sandbox
	std::string controlPipeCarry; // Partial last line carried between control pipe reads
	
	/* Private methods: */
	void rawDepthFrameDispatcher(const Kinect::FrameBuffer& frameBuffer); // Callback receiving raw depth frames from the Kinect camera; forwards them to the frame filter and rain maker objects
	void receiveFilteredFrame(const Kinect::FrameBuffer& frameBuffer); // Callback receiving filtered depth frames from the filter object
	void applyBrush(double px,double py,double radiusPx,double deltaRaw); // Adds a Gaussian dab to the sculpt offset layer around the given depth-image pixel
	void sculpt(const Geometry::Ray<Scalar,3>& ray,double dt,int sign); // Sculpts sand where the (camera-space) ray hits the base plane; sign +1 raises, -1 excavates
	void renderRainDisk(const Point& center,Scalar radius,GLfloat strength) const; // Renders a disk of rain, during rain processing
	void addWater(GLContextData& contextData) const; // Function to render geometry that adds water to the water table
	void addShockwaveWater(GLContextData& contextData) const; // Renders expanding water rings for active fistbump shockwaves
	void addGlobalWater(GLContextData& contextData) const; // Renders a full-domain quad that adds or removes water uniformly at globalWaterRate
	void runWorldCommand(const std::string& command); // Launches a world-switch script asynchronously and resets the auto-cycle clock
	void runNextWorldCommand(void); // Runs the configured next-world command (empty disables)
	void runPreviousWorldCommand(void); // Runs the configured previous-world command (empty disables)
	void resetWorldCycleClock(double now); // Resets the auto-cycle timer to the given application time
	void pauseUpdatesCallback(GLMotif::ToggleButton::ValueChangedCallbackData* cbData);
	void loadGridPropertyFileCallback(GLMotif::FileSelectionDialog::OKCallbackData* cbData);
	void saveGridPropertyFileCallback(GLMotif::FileSelectionDialog::OKCallbackData* cbData);
	void showWaterControlDialogCallback(Misc::CallbackData* cbData);
	void snowLineSliderCallback(GLMotif::TextFieldSlider::ValueChangedCallbackData* cbData);
	void snowMeltSliderCallback(GLMotif::TextFieldSlider::ValueChangedCallbackData* cbData);
	void waterSpeedSliderCallback(GLMotif::TextFieldSlider::ValueChangedCallbackData* cbData);
	void waterMaxStepsSliderCallback(GLMotif::TextFieldSlider::ValueChangedCallbackData* cbData);
	void waterModeRadioBoxCallback(GLMotif::RadioBox::ValueChangedCallbackData* cbData);
	void waterAttenuationSliderCallback(GLMotif::TextFieldSlider::ValueChangedCallbackData* cbData);
	void waterRoughnessApplyCallback(Misc::CallbackData* cbData);
	void waterAbsorptionApplyCallback(Misc::CallbackData* cbData);
	GLMotif::PopupMenu* createMainMenu(void);
	GLMotif::PopupWindow* createWaterControlDialog(void);
	
	/* Constructors and destructors: */
	public:
	Sandbox(int& argc,char**& argv);
	virtual ~Sandbox(void);
	
	/* Methods from class Vrui::Application: */
	virtual void toolDestructionCallback(Vrui::ToolManager::ToolDestructionCallbackData* cbData);
	virtual void frame(void);
	virtual void display(GLContextData& contextData) const;
	virtual void resetNavigation(void);
	virtual void eventCallback(EventID eventId,Vrui::InputDevice::ButtonCallbackData* cbData);
	
	/* Methods from class GLObject: */
	virtual void initContext(GLContextData& contextData) const;
	};

#endif
