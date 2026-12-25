/* The texts on the pages and for VoiceOver. English is what every other language gets. */
enum { T_WIFI, T_BLUETOOTH, T_GPS, T_BRIGHTNESS, T_VOLUME, T_LOCATION, T_ON, T_OFF, T_TURNING, T_MISSING, TEXTS };
static NSString *const texts[4][TEXTS] = {
    { @"Wi-Fi", @"Bluetooth", @"GPS", @"Brightness", @"Volume", @"Location Services", @"On", @"Off", @"Turning on", @"Unavailable" },
    { @"Wi-Fi", @"蓝牙", @"GPS", @"亮度", @"音量", @"定位服务", @"打开", @"关闭", @"正在打开", @"不可用" },
    { @"Wi-Fi", @"藍牙", @"GPS", @"亮度", @"音量", @"定位服務", @"開啟", @"關閉", @"正在開啟", @"無法使用" },
    { @"Wi-Fi", @"Bluetooth", @"GPS", @"明るさ", @"音量", @"位置情報サービス", @"オン", @"オフ", @"オンにしています", @"使用できません" },
};
