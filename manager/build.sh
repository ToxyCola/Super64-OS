#!/bin/sh
# Needs Mono's C# compiler. On Windows, csc from any Visual Studio takes the same arguments.
mcs -langversion:7 -sdk:4.5 -platform:anycpu -target:winexe -optimize+ -win32icon:app.ico -out:"Super64 Manager.exe" Core.cs Saves.cs Cheats.cs Ui.cs \
 -resource:carts.gz,carts.gz -resource:firmware.zip,firmware.zip -resource:app.ico,app.ico -resource:savetypes.txt,savetypes.txt -resource:cheats.gz,cheats.gz \
 -r:System.Drawing.dll -r:System.Windows.Forms.dll -r:System.IO.Compression.dll -r:System.IO.Compression.FileSystem.dll
