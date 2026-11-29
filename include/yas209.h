#pragma once
#include <Arduino.h>
#include <HTTPClient.h>
struct YasState {
  String transportState = "STOPPED";
  String title = "Not Playing";
  String artist = "Yamaha YAS-209";
  int volume = 25;
  bool isWifiStream = false;
};
String unescapeXml(String s) {
  s.replace("&lt;", "<"); s.replace("&gt;", ">");
  s.replace("&amp;", "&"); s.replace("&quot;", "\""); s.replace("&apos;", "\x27");
  return s;
}
String extractTag(const String& xml, const String& tag) {
  String openTag = "<" + tag, closeTag = "</" + tag + ">";
  int start = xml.indexOf(openTag);
  if (start < 0) return "";
  int gt = xml.indexOf(">", start);
  if (gt < 0) return "";
  int end = xml.indexOf(closeTag, gt + 1);
  if (end < 0) return "";
  return xml.substring(gt + 1, end);
}
String sendUpnpSoap(IPAddress ip, const char* path, const char* service, const char* action, const String& args = "") {
  HTTPClient http;
  String url = "http://" + ip.toString() + ":49152" + String(path);
  if (!http.begin(url)) return "";
  http.setTimeout(1500);
  http.addHeader("Content-Type", "text/xml; charset=\"utf-8\"");
  http.addHeader("SOAPACTION", "\"" + String(service) + "#" + String(action) + "\"");
  String body = "<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://xmlsoap.org\" s:encodingStyle=\"http://xmlsoap.org\"><s:Body><u:" + String(action) + " xmlns:u=\"" + String(service) + "\"><InstanceID>0</InstanceID>" + args + "</u:" + String(action) + "></s:Body></s:Envelope>";
  int code = http.POST(body);
  String resp = (code == 200) ? http.getString() : "";
  http.end();
  return resp;
}
void yasAction(IPAddress ip, const char* action) {
  String args = (String(action) == "Play") ? "<Speed>1</Speed>" : "";
  sendUpnpSoap(ip, "/upnp/control/rendertransport1", "urn:schemas-upnp-org:service:AVTransport:1", action, args);
}
void yasSetVolume(IPAddress ip, int vol) {
  vol = constrain(vol, 0, 100);
  sendUpnpSoap(ip, "/upnp/control/rendercontrol1", "urn:schemas-upnp-org:service:RenderingControl:1", "SetVolume", "<Channel>Master</Channel><DesiredVolume>" + String(vol) + "</DesiredVolume>");
}
void yasPoll(IPAddress ip, YasState& st) {
  String tResp = sendUpnpSoap(ip, "/upnp/control/rendertransport1", "urn:schemas-upnp-org:service:AVTransport:1", "GetTransportInfo");
  String ts = extractTag(tResp, "CurrentTransportState");
  if (ts.length() > 0) st.transportState = ts;
  String pResp = sendUpnpSoap(ip, "/upnp/control/rendertransport1", "urn:schemas-upnp-org:service:AVTransport:1", "GetPositionInfo");
  String uri = extractTag(pResp, "TrackURI");
  st.isWifiStream = (uri.startsWith("http") || uri.indexOf("pandora") >= 0 || uri.indexOf("spotify") >= 0);
  String meta = unescapeXml(extractTag(pResp, "TrackMetaData"));
  String title = extractTag(meta, "dc:title");
  String artist = extractTag(meta, "upnp:artist");
  String album = extractTag(meta, "upnp:album");
  if (title.length() == 0) {
    st.title = (uri.length() > 0) ? uri : "Idle / TV Input";
    st.artist = "Yamaha YAS-209";
  } else if (artist.length() == 0) {
    int dash = title.indexOf(" - ");
    if (dash > 0) { st.artist = title.substring(0, dash); st.title = title.substring(dash + 3); }
    else { st.title = title; st.artist = (album.length() > 0) ? album : "Live Radio"; }
  } else { st.title = title; st.artist = artist; }
  String vResp = sendUpnpSoap(ip, "/upnp/control/rendercontrol1", "urn:schemas-upnp-org:service:RenderingControl:1", "GetVolume", "<Channel>Master</Channel>");
  String volStr = extractTag(vResp, "CurrentVolume");
  if (volStr.length() > 0) st.volume = volStr.toInt();
}
