# Unbent Remote, setup (Mac)

Expo Go can't use Bluetooth, so this builds the app straight onto your phone.

1. Make the project (blank template), then go into it:
   npx create-expo-app@latest unbent-remote --template blank
   cd unbent-remote
2. Add Bluetooth and buffer:
   npx expo install react-native-ble-plx buffer
3. Replace App.js and app.json with the ones in this folder.
4. Build to your phone (plugged in by USB):
   iPhone:  npx expo run:ios --device
            (first time: Xcode needs your Apple ID under Settings > Accounts, and on the phone
             Settings > General > VPN & Device Management > trust your developer certificate.
             Developer Mode must be on: Settings > Privacy & Security > Developer Mode.)
   Android: turn on USB debugging, then  npx expo run:android
5. Upload unbent_ble.ino to the Nano. Open the app, tap Connect. It finds "Unbent" by name.
