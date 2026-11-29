/** Send one ASCII message to an existing local mailslot. */
var fso = new ActiveXObject("Scripting.FileSystemObject");
var stream = fso.OpenTextFile(WScript.Arguments(0), 8, false, 0);
stream.Write("AtomDL-JScript");
stream.Close();
