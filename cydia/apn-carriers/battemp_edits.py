"""HTC HD2 -> Hardware Check -> Battery: the battery's temperature from the next kernel (property BatteryTemperatureC of IOS6LeoBatteryTelemetry, whole degrees Celsius,
-10..54, helper "sensors"). Without the property, as on today's kernel, the row says Unknown. No row for the processor: no source for it. Page 8, after winkey2_edits.py. NOT compiled."""
FOLDER, FILES, INC_FILES, C_FILES = '', (), (), ()
H, P, T = 'hd2s_check.h', 'HD2CheckPages.inc', 'check_texts.py'
EDITS = [
    (H, '	int has_battery, mv, has_ma, ma, has_percent, percent;  /* percent: estimated */\n',
     '	int has_battery, mv, has_ma, ma, has_percent, percent;  /* percent: estimated */\n	int has_temp, temp;                                     /* of the battery, degrees Celsius */\n'),
    (P, '		_hd2ChargeKnown = Property(service, CFSTR("ChargingObservationKnown"), 0) == 1;\n',
     '''		long long warm = Property(service, CFSTR("BatteryTemperatureC"), 1 << 30);
		v->has_temp = v->has_battery && warm != 1 << 30;
		v->temp = v->has_temp ? (int)warm : 0;
		_hd2ChargeKnown = Property(service, CFSTR("ChargingObservationKnown"), 0) == 1;
'''),
    (P, '		return [self hd2Text:@"HC_NO_DATA"];                           /* the kernel\'s temperature is not calibrated */\n',
     '		return v->has_temp ? [NSString stringWithFormat:@"%d °C", v->temp] : [self hd2Text:@"HC_UNKNOWN"];       /* an older kernel does not tell it */\n'),
    (T, "'HC_TEMPERATURE': ('Temperature', '温度', '溫度', '温度'),", "'HC_TEMPERATURE': ('Battery Temperature', '电池温度', '電池溫度', 'バッテリー温度'),"),
    (T, "'HC_NO_DATA': ('No Data', '没有数据', '沒有資料', 'データなし'),", "'HC_UNKNOWN': ('Unknown', '未知', '未知', '不明'),"),
    (T, "The charge is an estimate.'", '''The charge is an estimate. The temperature is that of the battery, not of the processor. '
                        "It is calculated with HTC's table and is renewed about every 30 seconds."'''),
    (T, "电量是估计值。'", "电量是估计值。温度是电池的温度，不是处理器的温度，按 HTC 的对照表算出，约每 30 秒更新一次。'"),
    (T, "電量是估計值。'", "電量是估計值。溫度是電池的溫度，不是處理器的溫度，依 HTC 的對照表算出，約每 30 秒更新一次。'"),
    (T, "残量は推定値です。'", "残量は推定値です。温度はバッテリーの温度で、プロセッサの温度ではありません。HTC の換算表で計算し、約 30 秒ごとに更新します。'"),
]
