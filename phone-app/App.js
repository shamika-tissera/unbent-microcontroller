// Unbent Remote: controls the Unbent dock over Bluetooth (Nano 33 BLE Sense, name "Unbent").
// Sends the same text commands as the Serial Monitor and shows the dock's replies.
import React, { useEffect, useRef, useState } from "react";
import { SafeAreaView, View, Text, TouchableOpacity, ScrollView, TextInput, StyleSheet, Platform, PermissionsAndroid, StatusBar } from "react-native";
import { BleManager } from "react-native-ble-plx";
import { Buffer } from "buffer";

const SERVICE = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
const RX = "6e400002-b5a3-f393-e0a9-e50e24dcca9e"; // phone -> dock
const TX = "6e400003-b5a3-f393-e0a9-e50e24dcca9e"; // dock -> phone
const manager = new BleManager();

async function askPermissions() {
  if (Platform.OS !== "android") return true;
  const res = await PermissionsAndroid.requestMultiple([
    PermissionsAndroid.PERMISSIONS.BLUETOOTH_SCAN,
    PermissionsAndroid.PERMISSIONS.BLUETOOTH_CONNECT,
    PermissionsAndroid.PERMISSIONS.ACCESS_FINE_LOCATION,
  ]);
  return Object.values(res).every((v) => v === PermissionsAndroid.RESULTS.GRANTED);
}

function Btn({ label, onPress, kind, disabled }) {
  return (
    <TouchableOpacity onPress={onPress} disabled={disabled}
      style={[styles.btn, kind === "main" && styles.btnMain, kind === "stop" && styles.btnStop, disabled && styles.btnOff]}>
      <Text style={[styles.btnText, (kind === "main" || kind === "stop") && styles.btnTextLight]}>{label}</Text>
    </TouchableOpacity>
  );
}

function Section({ title, children }) {
  return (
    <View style={styles.section}>
      <Text style={styles.sectionTitle}>{title}</Text>
      <View style={styles.row}>{children}</View>
    </View>
  );
}

export default function App() {
  const [status, setStatus] = useState("Not connected");
  const [device, setDevice] = useState(null);
  const [log, setLog] = useState([]);
  const [custom, setCustom] = useState("");
  const [prompt, setPrompt] = useState(false);
  const scroll = useRef(null);

  const addLog = (line) => {
    setLog((l) => [...l.slice(-150), line]);
    if (/press Next/i.test(line)) setPrompt(true);
    if (/Calibrated|Done\.|Stopped\./.test(line)) setPrompt(false);
  };

  useEffect(() => () => manager.destroy(), []);

  const connect = async () => {
    if (!(await askPermissions())) { setStatus("Bluetooth permission denied"); return; }
    setStatus("Looking for Unbent...");
    manager.startDeviceScan(null, null, async (error, d) => {
      if (error) { setStatus("Scan error: " + error.message); return; }
      if (d && (d.name === "Unbent" || d.localName === "Unbent")) {
        manager.stopDeviceScan();
        try {
          setStatus("Connecting...");
          let dev = await d.connect();
          if (Platform.OS === "android") dev = await dev.requestMTU(185);
          dev = await dev.discoverAllServicesAndCharacteristics();
          dev.monitorCharacteristicForService(SERVICE, TX, (err, ch) => {
            if (err || !ch?.value) return;
            addLog(Buffer.from(ch.value, "base64").toString("utf8"));
          });
          dev.onDisconnected(() => { setDevice(null); setStatus("Disconnected"); });
          setDevice(dev);
          setStatus("Connected to Unbent");
          send("p", dev);
        } catch (e) { setStatus("Connect failed: " + e.message); }
      }
    });
    setTimeout(() => manager.stopDeviceScan(), 15000);
  };

  const send = async (cmd, dev = device) => {
    if (!dev) { setStatus("Connect first"); return; }
    try {
      await dev.writeCharacteristicWithResponseForService(SERVICE, RX, Buffer.from(cmd, "utf8").toString("base64"));
      addLog("> " + cmd);
    } catch (e) { addLog("send failed: " + e.message); }
  };

  const on = !!device;
  return (
    <SafeAreaView style={styles.page}>
      <StatusBar barStyle="dark-content" />
      <View style={styles.header}>
        <Text style={styles.title}>Unbent</Text>
        <Text style={styles.status}>{status}</Text>
        {!on && <Btn label="Connect" kind="main" onPress={connect} />}
      </View>
      <ScrollView contentContainerStyle={{ paddingBottom: 12 }}>
        <Section title="Put shoes on">
          <Btn label="Run 1 cycle" kind="main" disabled={!on} onPress={() => send("c1")} />
          <Btn label="Run 10" disabled={!on} onPress={() => send("c10")} />
          <Btn label="Stop" kind="stop" disabled={!on} onPress={() => send("x")} />
        </Section>
        <Section title="Take shoes off">
          <Btn label="Loosen laces" kind="main" disabled={!on} onPress={() => send("o")} />
        </Section>
        <Section title="Heel sensor">
          <Btn label="Calibrate" disabled={!on} onPress={() => send("k")} />
          <Btn label="Next" kind={prompt ? "main" : undefined} disabled={!on} onPress={() => send("n")} />
          <Btn label="Live reading" disabled={!on} onPress={() => send("r")} />
        </Section>
        <Section title="Laces">
          <Btn label="Tighten 1 turn" disabled={!on} onPress={() => send("t1")} />
          <Btn label="Loosen 1 turn" disabled={!on} onPress={() => send("t-1")} />
          <Btn label="Faster" disabled={!on} onPress={() => send("v800")} />
          <Btn label="Stronger" disabled={!on} onPress={() => send("v1200")} />
        </Section>
        <Section title="Motor lift">
          <Btn label="Up" disabled={!on} onPress={() => send("m0.05")} />
          <Btn label="Down" disabled={!on} onPress={() => send("m-0.05")} />
          <Btn label="Set zero" disabled={!on} onPress={() => send("z")} />
        </Section>
        <Section title="Shoehorn">
          <Btn label="Up" disabled={!on} onPress={() => send("s10")} />
          <Btn label="Down" disabled={!on} onPress={() => send("s-10")} />
          <Btn label="Set zero" disabled={!on} onPress={() => send("y")} />
          <Btn label="Where?" disabled={!on} onPress={() => send("p")} />
        </Section>
        <View style={styles.section}>
          <Text style={styles.sectionTitle}>Any command</Text>
          <View style={styles.row}>
            <TextInput style={styles.input} value={custom} onChangeText={setCustom} placeholder="e.g. h0.3" autoCapitalize="none" autoCorrect={false} />
            <Btn label="Send" disabled={!on || !custom} onPress={() => { send(custom.trim()); setCustom(""); }} />
          </View>
        </View>
        <View style={styles.section}>
          <Text style={styles.sectionTitle}>Dock says</Text>
          <ScrollView style={styles.log} ref={scroll} onContentSizeChange={() => scroll.current?.scrollToEnd({ animated: true })}>
            {log.map((l, i) => <Text key={i} style={styles.logLine}>{l}</Text>)}
          </ScrollView>
        </View>
      </ScrollView>
    </SafeAreaView>
  );
}

const styles = StyleSheet.create({
  page: { flex: 1, backgroundColor: "#fff" },
  header: { padding: 16, paddingBottom: 8 },
  title: { fontSize: 30, fontWeight: "700", color: "#111" },
  status: { fontSize: 15, color: "#111", marginVertical: 6 },
  section: { paddingHorizontal: 16, paddingTop: 12 },
  sectionTitle: { fontSize: 17, fontWeight: "600", color: "#111", marginBottom: 8 },
  row: { flexDirection: "row", flexWrap: "wrap", gap: 8, alignItems: "center" },
  btn: { borderWidth: 1, borderColor: "#111", borderRadius: 10, paddingVertical: 12, paddingHorizontal: 16 },
  btnMain: { backgroundColor: "#152657", borderColor: "#152657" },
  btnStop: { backgroundColor: "#b91c1c", borderColor: "#b91c1c" },
  btnOff: { opacity: 0.35 },
  btnText: { fontSize: 16, color: "#111" },
  btnTextLight: { color: "#fff", fontWeight: "600" },
  input: { flex: 1, minWidth: 140, borderWidth: 1, borderColor: "#111", borderRadius: 10, padding: 12, fontSize: 16 },
  log: { height: 220, borderWidth: 1, borderColor: "#ddd", borderRadius: 10, padding: 10 },
  logLine: { fontSize: 13, color: "#111", fontFamily: Platform.OS === "ios" ? "Menlo" : "monospace" },
});
