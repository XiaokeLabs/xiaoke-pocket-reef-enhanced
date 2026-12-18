"""Compile the device business handlers against the test's host adapters."""
from pathlib import Path
import sys

main = Path("main/main.cpp").read_text()
network = Path("main/environment.cpp").read_text()


def section(source, start, end):
    left = source.index(start)
    return source[left:source.index(end, left)]


restart_handler = section(main, "        if(key.action==Control::Restart)", "        if(displayFailures) key=")
code = [
    section(main, "class Progress {", "\n}\n}\nextern"),
    section(network, "struct Profile {", "std::unique_ptr<reef_board"),
    "NetworkView status{};\nProfile profile{};\n",
    section(network, "bool lookupPlace(", "void event("),
    section(network, "bool closeSetup(", "esp_err_t show("),
    section(network, "esp_err_t settings(", "bool openSetup("),
    section(network, "struct Forecast {", "// This task owns"),
    section(network, "bool chooseCity(", "void requestSetup("),
    section(network, "NetworkView networkView()", "\n}"),
    """bool replayDeviceControl(Tank& tank,UI& ui,Page& climateReturn,const NetworkView& net,ControlEvent key) {
    bool dirty=false;
    char volumeMessage[48]{};
    const auto notice=[](const char*){};
""",
    section(main, "        const auto changeToy=", "        controls.focus("),
    "\n    return dirty;\n}\n",
    """void replayNetworkCycle(esp_netif_t* stationNet,PlayServer& play,httpd_handle_t& server,
                        int64_t now,int64_t& setupEnds,int64_t& nextPlay,int64_t& nextConnect) {
    const int idleMode=1,setupMode=2;
""",
    section(network, "        if (server && now>=setupEnds)", "        if (now>=nextConnect)"),
    "\n}\n",
    "void replayRestart(ControlEvent key) {\n",
    restart_handler,
    "\n}\n",

]
Path(sys.argv[1]).write_text("\n".join(code))

server = Path("main/play_server.cpp").read_text()
Path(sys.argv[1]).with_name("mailbox.inc").write_text(
    section(server, "struct Mailbox {", "bool local(")
    + section(server, "bool pollPlay(", "void PlayServer::stop(")
    + """static std::string request(const std::string& command,const std::string& basis) {
    assert(command.size()<sizeof(box.command) && basis.size()<sizeof(box.basis));
    std::strcpy(box.command,command.c_str());
    std::strcpy(box.basis,basis.c_str());
    """
    + section(server, "{\n        std::lock_guard<std::mutex> lock(box.mutex);", "    if(!box.answer[0])")
    + '    return box.answer[0]?box.answer:"busy";\n}\n'
)
