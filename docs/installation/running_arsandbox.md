# Running the Augmented Reality Sandbox

At this point, the ARSandbox is configured, calibrated, and ready to run.

## Step 1: Run the ARSandbox

To run the main ARSandbox application, run in a terminal window:

```sh
cd ~/src/arsandbox
./bin/SARndbox -uhm -fpv
```

The `-uhm` argument tells the `SARndbox` application to apply an elevation color map to the sand surface, and the `-fpv` argument tells it to use the projector/camera calibration collected in [Step 6 in "System Integration, Configuration, and Calibration"](system_integration.md#step-6-projector-or-camera-calibration).

!!! tip "Running without a Kinect sensor (recorded data)"
    `SARndbox` can run without a physical sensor by replaying recorded depth/color streams. Add `-f <frameFilePrefix>` to load `<frameFilePrefix>.color` and `<frameFilePrefix>.depth` instead of reading from a live camera — useful for testing and development.

!!! warning
    Set the window of `SARndbox` to full-screen mode by pressing ++f11++, or the projector/camera calibration will not line up.
