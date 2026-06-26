Put the trigger video here as:

    trigger.mp4

It is compiled into the DLL as an RCDATA resource (id 200, see video.rc) and
played once, as a top-most overlay, the first time a host-process window with a
client width greater than 1600px appears.

The build will FAIL with "cannot open file assets\trigger.mp4" until this file
exists. To use a different filename, edit the path in ..\video.rc.
