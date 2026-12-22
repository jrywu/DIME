# Notification window lifetime on focus loss

The fix keeps the window and its presenter alive when Windows calls DIME again during window destruction.

DIME removes the notification or candidate window from its slot before it destroys the window. A nested cleanup then finds an empty slot. CKeepAlive keeps a reference to the presenter while its method runs. A presenter that has shut down cannot open a new notification window.

The regression test checks that a nested cleanup leaves both objects valid until the outer call completes.

In the fix branch VM test, Notepad stopped in 10 of 10 runs before the correction and 0 of 12 after it. The VM test used the x64 Release C++ build of af2526b. The integration uses the same presenter code in both builds.
