# Province hit testing

Screen pixels are inverse-transformed through the same map aspect correction,
camera zoom and pan used by the vertex shader. A 64×32 uniform-grid broad phase
narrows candidates before exact point-in-ring checks against immutable province
geometry. Disconnected polygon fragments are supported. Taps outside the map
return no province.

Picking is dispatched on the GLSurfaceView render thread so it is ordered with
camera updates and renderer lifecycle work. The Android UI displays the selected
map-local province ID. Visible selection highlighting and province information
panels are future UI work.

The 7,000-province Android stress asset is generated deterministically from a
regular 100×70 grid during Gradle preBuild. It is for load, mesh, rendering and
picking tests on a physical handset. It is synthetic, not geographic data.
