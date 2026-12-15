Option Explicit
Dim processes, proc, build, interp, work, count, veto, bridge, parent, family, ancestry, ppid, marker, backend
Set processes = GetObject("winmgmts:\\.\root\cimv2").ExecQuery("SELECT Name,ProcessId,ParentProcessId,CommandLine FROM Win32_Process")
Set family = CreateObject("Scripting.Dictionary")
Set ancestry = CreateObject("Scripting.Dictionary")
For Each proc In processes
    family.Add CStr(proc.ProcessId), proc.Name
    ancestry.Add CStr(proc.ProcessId), CStr(proc.ParentProcessId)
Next
Set bridge = New RegExp
bridge.IgnoreCase = True
bridge.Global = True
bridge.Pattern = "mcp-for-blender(\.exe)?|blender[-_]mcp"
Set build = New RegExp
build.IgnoreCase = True
build.Pattern = "^(UnrealEditor.*|UnrealBuildTool|UnrealHeaderTool|AutomationTool|ShaderCompileWorker|LiveCodingConsole|CrashReportClientEditor|MSBuild|cl|clang.*|link|lld.*|rc|mspdbsrv|cmake|ninja|blender.*|Cycles|compact)\.exe$"
Set interp = New RegExp
interp.IgnoreCase = True
interp.Pattern = "^(dotnet|cmd|powershell|pwsh|pythonw?|wsl)\.exe$"
Set work = New RegExp
work.IgnoreCase = True
work.Pattern = "UnrealBuildTool|UnrealEditor|AutomationTool|BuildEditor\.bat|RunUAT\.bat|ShaderCompileWorker|LiveCoding|\bblender\b|\bCycles\b|\bcompact\.exe\b|\bMSBuild\b|RunUBT|ImportKeelShell|\bcmake\b|\bninja\b"
Set backend = New RegExp
backend.IgnoreCase = True
backend.Pattern = "--background|--render|\.blend(\b|$)|blender\.exe|\bCycles\b|Unreal|\bcompact\.exe\b|\bMSBuild\b|\bcmake\b|\bninja\b"
count = 0
veto = False
For Each proc In processes
    count = count + 1
    If build.Test(proc.Name) Then
        WScript.Echo "busy " & proc.Name & " PID " & proc.ProcessId
        veto = True
    ElseIf interp.Test(proc.Name) Then
        If IsNull(proc.CommandLine) Or IsEmpty(proc.CommandLine) Then
            WScript.Echo "unavailable command line " & proc.Name & " PID " & proc.ProcessId
            veto = True
        ElseIf work.Test(proc.CommandLine) Then
            ppid = CStr(proc.ParentProcessId)
            parent = "unknown"
            If family.Exists(ppid) Then parent = family(ppid)
            marker = "none"
            If bridge.Test(proc.CommandLine) Then marker = bridge.Execute(proc.CommandLine)(0).Value
            If LCase(parent) = "python.exe" And ancestry.Exists(ppid) Then
                If family.Exists(ancestry(ppid)) Then parent = parent & "/" & family(ancestry(ppid))
            End If
            If LCase(proc.Name) = "python.exe" And LCase(marker) = "mcp-for-blender.exe" And (LCase(parent) = "mcp-for-blender.exe" Or LCase(parent) = "python.exe/mcp-for-blender.exe") And Not backend.Test(bridge.Replace(proc.CommandLine, "")) Then
                WScript.Echo "proxy only " & proc.Name & " PID " & proc.ProcessId & " parent chain " & parent & " launcher marker " & marker
            Else
                WScript.Echo "busy command line " & proc.Name & " PID " & proc.ProcessId & " parent " & parent & " PID " & ppid & " matched " & work.Execute(proc.CommandLine)(0).Value & " bridge marker " & marker
                veto = True
            End If
        End If
    End If
Next
WScript.Echo "checked process count " & count
If veto Or count < 2 Then WScript.Quit 2
