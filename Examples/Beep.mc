# Calls Win32 function Beep()

extern function Beep(frequency, duration) from "Kernel32.dll"

function main()
{
    Beep(750, 2000);
}

main();
