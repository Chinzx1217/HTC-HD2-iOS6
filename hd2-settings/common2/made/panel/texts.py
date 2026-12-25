"""The pages' texts: one line a key, English / simplified / traditional Chinese / Japanese. English is what every other language gets.
B6's texts are taken over from hd2-settings\\panel\\texts.py; here are the new ones and the Japanese of the old ones."""
import importlib.util
import os
import re

spec = importlib.util.spec_from_file_location('b6_texts', os.environ['HD2_WORK'] + r'\\hd2-settings\\panel\\texts.py')
b6 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(b6)

OLD_JAPANESE = (
    'グラフィックス', 'GPU を使用', '高速描画',
    '「GPU を使用」を変更すると、画面が一度再起動し、開いている App は終了します。',
    '前回の起動が途中で終わったため、今回は GPU を使っていません。次回の起動から GPU に戻ります。',
    'GPU が停止したため、通常の表示になっています。次回の起動で GPU をもう一度使います。',
    'メモリカードの HD2SAVE.BIN に書き込めないため、GPU は自動では始まりません。',
    '今回の起動では GPU がオフになっています。',
    '今回の起動では GPU を使用できません。',
    '本体', 'バイブレーション', 'App 内の戻るキー', '充電ランプ',
    '「App 内の戻るキー」をオンにした後は、App を開き直してください。',
    '状態', '描画', 'GPU', 'プロセッサ', 'カーネル', 'バッテリー電圧', 'バッテリー電流',
    'パソコンから送ったファイルは、再起動すると消えます。')
NEW = {
    'KEY_VIBRATION': ('Keyboard Vibration', '键盘震动', '鍵盤震動', 'キーボードの振動'),
    'STRENGTH': ('Strength', '强度', '強度', '強さ'),
    'LIGHTLY': ('Light', '轻', '輕', '弱'),
    'MIDDLE': ('Medium', '中', '中', '中'),
    'STRONG': ('Strong', '强', '強', '強'),
    'WINDOWS_KEY': ('Windows Key', 'Windows 键', 'Windows 鍵', 'Windows キー'),
    'WIN_PRESS': ('Press', '按一下', '按一下', '押したとき'),
    'WIN_HOLD': ('Press and Hold', '按住', '按住', '長押ししたとき'),
    'WIN_ACTION': ('Action', '功能', '功能', '動作'),
    'WIN_NOTHING': ('None', '无', '無', 'なし'),
    'WIN_SHOT': ('Screenshot', '截屏', '截圖', 'スクリーンショット'),
    'WIN_TORCH': ('Flashlight', '手电筒', '手電筒', '懐中電灯'),
    'WIN_SILENT': ('Mute', '静音', '靜音', '消音'),
    'WIN_LOCKS': ('Lock', '锁定', '鎖定', 'ロック'),
    'WIN_VOICE': ('Voice Memos', '语音备忘录', '語音備忘錄', 'ボイスメモ'),
    'WIN_PHOTO': ('Camera', '相机', '相機', 'カメラ'),
    'WIN_OPENS': ('Open an App', '打开 App', '打開 App', 'App を開く'),
    'WIN_APP_ROW': ('App', 'App', 'App', 'App'),
    'WIN_NO_APP': ('None', '无', '無', 'なし'),
    'WIN_NOTE': ('On the lock screen, only Screenshot, Flashlight and Mute work. Unlock the phone first to open an app.',
                 '在锁定屏幕上，只有截屏、手电筒和静音可用。要打开 App，请先解锁手机。', '在鎖定畫面上，只有截圖、手電筒和靜音可用。要打開 App，請先解鎖手機。',
                 'ロック画面で使えるのは、スクリーンショット、懐中電灯、消音だけです。App を開くには、先にロックを解除してください。'),
    'WIN_NOTE_VOICE': ('On the lock screen, only Screenshot, Flashlight, Mute and Voice Control work. Unlock the phone first to open an app.',
                       '在锁定屏幕上，只有截屏、手电筒、静音和语音控制可用。要打开 App，请先解锁手机。', '在鎖定畫面上，只有截圖、手電筒、靜音和語音控制可用。要打開 App，請先解鎖手機。',
                       'ロック画面で使えるのは、スクリーンショット、懐中電灯、消音、音声コントロールだけです。App を開くには、先にロックを解除してください。'),
    'HOME_VOICE': ('Voice Control', '语音控制', '語音控制', '音声コントロール'),
    'HOME_VOICE_NOTE': ('When this is on, press and hold the Home button to open Voice Control. When it is off, holding the Home button does nothing.',
                        '打开后，按住主屏幕按钮可打开语音控制。关闭后，按住主屏幕按钮不会有任何反应。', '開啟後，按住主畫面按鈕可打開語音控制。關閉後，按住主畫面按鈕不會有任何反應。',
                        'オンにすると、ホームボタンを長押しして音声コントロールを開けます。オフにすると、ホームボタンを長押ししても何も起こりません。'),
    'WIN_HOLD_NOTE': ('Because Press and Hold is in use, the action for Press starts when you let go of the key.', '由于设置了“按住”，“按一下”的功能会在松开按键时执行。',
                      '由於設定了「按住」，「按一下」的功能會在放開按鍵時執行。', '「長押ししたとき」を設定しているため、「押したとき」の動作はキーを離したときに始まります。'),
    'WIN_PHOTO_NOTE': ('The camera of this phone does not work yet. The app opens but shows no picture.', '这部手机的摄像头目前还不能使用。App 会打开，但没有画面。',
                       '這部手機的相機鏡頭目前還不能使用。App 會打開，但沒有畫面。', 'この本体のカメラはまだ使えません。App は開きますが、映像は出ません。'),
    'KEYS': ('Key Lights', '按键灯', '按鍵燈', 'キーのライト'),
    'TIMEOUT': ('Turn Off After', '自动熄灭', '自動熄滅', '消灯までの時間'),
    'ALWAYS': ('With the Screen', '跟随屏幕', '跟隨螢幕', '画面と同じ'),
    'WHOLE_SECONDS': ('%d Seconds', '%d 秒', '%d 秒', '%d 秒'),
    'PART_SECONDS': ('%d.%d Seconds', '%d.%d 秒', '%d.%d 秒', '%d.%d 秒'),
    'AT_ONCE': ('At Once', '立即', '立即', 'すぐに'),
    'EFFECT': ('Effect', '效果', '效果', '効果'),
    'ANIMATION': ('Animation', '动画', '動畫', 'アニメーション'),
    'ANIM_NONE': ('None', '无', '無', 'なし'),
    'ANIM_FADE': ('Fade', '淡入淡出', '淡入淡出', 'フェード'),
    'ANIM_BREATH': ('Breathing', '呼吸', '呼吸', '呼吸'),
    'ANIM_BLINK': ('Double Blink', '闪两下', '閃兩下', '2 回点滅'),
    'ANIM_FLASH': ('Flash on Key Press', '按键时闪一下', '按鍵時閃一下', 'キーを押すと点滅'),
    'FADE_IN': ('Fade In', '淡入时长', '淡入時間', 'フェードイン'),
    'FADE_OUT': ('Fade Out', '淡出时长', '淡出時間', 'フェードアウト'),
    'BREATH': ('One Breath', '一次呼吸', '一次呼吸', '1 回の呼吸'),
    'PREVIEW': ('Preview', '预览', '預覽', 'プレビュー'),
    'MISSED': ('Missed Notifications', '未读通知提醒', '未讀通知提醒', '未確認の通知'),
    'MISSED_NOTE': ('While the screen is off, the keys breathe up to 20 times for a missed notification.',
                    '屏幕关闭时，如果有未读通知，按键灯会像呼吸一样闪动，最多 20 次。',
                    '螢幕關閉時，如果有未讀通知，按鍵燈會像呼吸一樣閃動，最多 20 次。',
                    '画面が消えているとき、未確認の通知があると、キーのライトが最大 20 回ゆっくり光ります。'),
    'MISSED_NEEDS': ('To use this, turn on Charging Light on the HTC HD2 page.', '要使用此功能，请在 HTC HD2 页面打开“充电指示灯”。',
                     '要使用此功能，請在 HTC HD2 頁面開啟「充電指示燈」。', '使用するには、HTC HD2 の画面で「充電ランプ」をオンにしてください。'),
    'DEFAULTS': ('Back to Defaults', '恢复默认', '回復預設值', '初期設定に戻す'),
    'WIFI': ('Wi-Fi', 'Wi-Fi', 'Wi-Fi', 'Wi-Fi'),
    'WIFI_ALWAYS': ('Always Keep Wi-Fi On', '始终开启 Wi-Fi', '永遠開啟 Wi-Fi', 'Wi-Fi を常にオン'),
    'WIFI_NOTE': ('Off: Wi-Fi disconnects shortly after the screen goes dark and comes back when you wake the phone. On: it stays connected and uses more battery.',
                  '关闭：屏幕熄灭后不久断开 Wi-Fi，唤醒手机时自动连回。打开：一直保持连接，更耗电。',
                  '關閉：螢幕熄滅後不久中斷 Wi-Fi，喚醒手機時自動連回。開啟：一直保持連線，較耗電。',
                  'オフ：画面が消えると少し後に Wi-Fi が切れ、スリープを解除すると再接続します。オン：接続を保ちますが、電池の消費が増えます。'),
    'GPS': ('GPS', 'GPS', 'GPS', 'GPS'),
    'GPS_SWITCH': ('GPS (Test)', 'GPS（测试）', 'GPS（測試）', 'GPS（テスト）'),
    'GPS_NOTE_TEST': ('Turns the GPS receiver on for up to 15 minutes to see if it receives satellites. Try it outdoors; the first position can take several minutes. '
                      'Apps get no position yet. After a restart it is off.',
                      '打开 GPS 接收器，最多 15 分钟，看看能不能收到卫星。请在室外试，第一次定位可能要几分钟。目前 App 还不能使用位置。重启后会关闭。',
                      '開啟 GPS 接收器，最多 15 分鐘，看看能不能收到衛星。請在戶外試，第一次定位可能要幾分鐘。目前 App 還不能使用位置。重新開機後會關閉。',
                      'GPS 受信機を最長 15 分間オンにし、衛星を受信できるか確かめます。屋外で試してください。最初の測位には数分かかることがあります。App はまだ位置を使えません。再起動するとオフになります。'),
    'GPS_NOTE_APPS': ('Turns the GPS receiver on for up to 15 minutes to see if it receives satellites. Apps do not need this: with Location Services on '
                      '(Settings > Privacy), iOS turns the receiver on when an app asks for your location.',
                      '打开 GPS 接收器，最多 15 分钟，看看能不能收到卫星。App 不需要打开这个开关：只要在“设置”>“隐私”里打开定位服务，App 需要位置时 iOS 会自动打开接收器。',
                      '開啟 GPS 接收器，最多 15 分鐘，看看能不能收到衛星。App 不需要開啟這個開關：只要在「設定」>「隱私權」裡開啟定位服務，App 需要位置時 iOS 會自動開啟接收器。',
                      'GPS 受信機を最長 15 分間オンにし、衛星を受信できるか確かめます。App にはこのスイッチは必要ありません。「設定」>「プライバシー」で位置情報サービスをオンにすると、App が位置を求めたときに iOS が受信機をオンにします。'),
    'GPS_RECEIVER': ('Receiver', '接收器', '接收器', '受信機'),
    'GPS_IS_OFF': ('Off', '关', '關', 'オフ'),
    'GPS_STARTS': ('Starting…', '正在启动…', '正在啟動…', '起動中…'),
    'GPS_SEARCHES': ('Searching…', '正在搜索…', '正在搜尋…', '検索中…'),
    'GPS_FOUND': ('Position Found', '已定位', '已定位', '測位しました'),
    'GPS_RESTS': ('Nothing Found, Waits', '没找到，稍后再试', '找不到，稍後再試', '見つからず待機中'),
    'GPS_FAILS': ('Failed (%d)', '失败（%d）', '失敗（%d）', '失敗（%d）'),
    'GPS_LISTED': ('Satellites Listed', '列出的卫星', '列出的衛星', '一覧にある衛星'),
    'GPS_HEARD': ('With Signal', '有信号的卫星', '有訊號的衛星', '信号のある衛星'),
    'GPS_USED': ('Used for Position', '用于定位的卫星', '用於定位的衛星', '測位に使用中'),
    'GPS_BEST': ('Best Signal', '最强信号', '最強訊號', '最も強い信号'),
    'COMPASS': ('Compass', '指南针', '指南針', 'コンパス'),
    'TURN': ('Turn by 90 Degrees', '旋转 90 度', '旋轉 90 度', '90 度回す'),
    'TURN_NOTE': ('Compare north with a compass that is right. If this phone is off by about 90, 180 or 270 degrees, tap until both agree.',
                  '请和准确的指南针对比北方。如果这台手机差了大约 90、180 或 270 度，请点到两边一致为止。',
                  '請和準確的指南針對比北方。如果這支手機差了大約 90、180 或 270 度，請點到兩邊一致為止。',
                  '正しいコンパスと北を比べてください。約 90、180、270 度ずれているときは、同じになるまでタップします。'),
    'CALIBRATE': ('Calibrate', '校准', '校準', '調整'),
    'CAL_NOTE': ('Move away from metal, magnets, the PC and other phones, and unplug the cable. Tap Start, hold the phone still for two seconds, turn it slowly to '
                 'another position and hold it still again. The phone vibrates each time it has a position.',
                 '请离开金属、磁铁、电脑和其他手机，并拔掉充电线。点“开始”，把手机拿稳两秒，再慢慢转到另一个姿势，再拿稳。每记下一个姿势，手机会振动一下。',
                 '請離開金屬、磁鐵、電腦和其他手機，並拔掉充電線。點「開始」，把手機拿穩兩秒，再慢慢轉到另一個姿勢，再拿穩。每記下一個姿勢，手機會震動一下。',
                 '金属、磁石、パソコン、ほかの電話から離れ、ケーブルを抜いてください。「開始」をタップし、本体を 2 秒止め、ゆっくり別の向きに変えてまた止めます。向きを 1 つ記録するたびに振動します。'),
    'CAL_START': ('Start', '开始', '開始', '開始'),
    'CAL_STOP': ('Stop', '停止', '停止', '停止'),
    'CAL_RUNS': ('First the six sides below, then a few tilted positions, each time facing another wall of the room.',
                 '先做下面六个面，再做几个倾斜的姿势，每次朝向房间的不同方向。', '先做下面六個面，再做幾個傾斜的姿勢，每次朝向房間的不同方向。',
                 'まず下の 6 つの面、次に斜めの向きをいくつか、毎回部屋の違う方向に向けてください。'),
    'CAL_NOW': ('Now', '现在', '現在', '今'),
    'CAL_COUNT': ('Positions', '已记下的姿势', '已記下的姿勢', '記録した向き'),
    'CAL_SIDES': ('Six Sides', '六个面', '六個面', '6 つの面'),
    'SIDE_UP': ('Flat, Screen Up', '平放，屏幕朝上', '平放，螢幕朝上', '水平、画面が上'),
    'SIDE_DOWN': ('Flat, Screen Down', '平放，屏幕朝下', '平放，螢幕朝下', '水平、画面が下'),
    'SIDE_UPRIGHT': ('Upright', '竖直', '直立', '縦に立てる'),
    'SIDE_HEAD': ('Upside Down', '倒过来竖直', '上下顛倒直立', '上下逆に立てる'),
    'SIDE_LEFT': ('On Its Left Edge', '左侧边朝下', '左側邊朝下', '左の側面が下'),
    'SIDE_RIGHT': ('On Its Right Edge', '右侧边朝下', '右側邊朝下', '右の側面が下'),
    'SIDE_NEXT': ('Next', '下一个', '下一個', '次'),
    'SAY_NO_VALUES': ('No Values', '没有读数', '沒有讀數', '値がありません'),
    'SAY_NEAR_METAL': ('Too Near Metal', '太靠近金属', '太靠近金屬', '金属に近すぎます'),
    'SAY_MOVES': ('Hold It Still', '请拿稳', '請拿穩', '止めてください'),
    'SAY_STAY': ('Stay…', '保持不动…', '保持不動…', 'そのまま…'),
    'SAY_NEXT': ('Next Position', '换下一个姿势', '換下一個姿勢', '次の向きへ'),
    'CAL_SAVES': ('Saving…', '正在保存…', '正在儲存…', '保存中…'),
    'CAL_GOOD': ('Good. The compass is corrected and stays so after a restart.', '良好。指南针已校准，重启后仍然有效。', '良好。指南針已校準，重新開機後仍然有效。',
                 '良好です。コンパスを調整しました。再起動後も有効です。'),
    'CAL_TURNED': ('Good. The compass is corrected, and its direction was changed too. Please compare north with a compass that is right.',
                   '良好。指南针已校准，方向也改了。请和准确的指南针对比一次北方。', '良好。指南針已校準，方向也改了。請和準確的指南針對比一次北方。',
                   '良好です。コンパスを調整し、方向も変更しました。正しいコンパスと北を比べてください。'),
    'CAL_BAD': ('Not good, nothing was changed. Go further away from metal and magnets, unplug the cable and hold the phone in more different directions.',
                '不理想，没有做任何更改。请离金属和磁铁更远，拔掉充电线，并把手机转到更多不同的方向。',
                '不理想，沒有做任何更改。請離金屬和磁鐵更遠，拔掉充電線，並把手機轉到更多不同的方向。',
                'うまくいきませんでした。何も変更していません。金属や磁石からもっと離れ、ケーブルを抜き、もっといろいろな方向に向けてください。'),
    'CAL_LATE': ('Five minutes are over, nothing was changed. Tap Start to try again.', '已超过五分钟，没有做任何更改。点“开始”重试。',
                 '已超過五分鐘，沒有做任何更改。點「開始」重試。', '5 分たったので終了しました。何も変更していません。「開始」でもう一度試せます。'),
    'CAL_REFUSED': ('The phone did not take the values. Tap Start to try again.', '手机没有接受这些数值。点“开始”重试。', '手機沒有接受這些數值。點「開始」重試。',
                    '値を設定できませんでした。「開始」でもう一度試してください。'),
    'CAL_CRASHED': ('The correction was turned off after a crash.', '死机后，校准已关闭。', '當機後，校準已關閉。', '停止した後、調整はオフになりました。'),
    'CAL_UNDO': ('Use Values Before', '恢复校准前', '回復校準前', '調整前に戻す'),
    'CAL_UNDO_NOTE': ('Goes back to how the compass was before the last calibration.', '回到上一次校准之前的状态。', '回到上一次校準之前的狀態。',
                      '前回の調整をする前の状態に戻します。'),
    'CAL_UNDONE': ('The compass is as before the last calibration.', '指南针已回到上一次校准之前的状态。', '指南針已回到上一次校準之前的狀態。',
                   'コンパスは前回の調整前の状態です。'),
    'MEMORY': ('Memory', '内存', '記憶體', 'メモリ'),
    'MEM_TOTAL': ('Managed by iOS', 'iOS 管理的总量', 'iOS 管理的總量', 'iOS が管理する量'),
    'MEM_USED': ('Used', '已用', '已使用', '使用中'),
    'MEM_FREE': ('Free', '空闲', '閒置', '空き'),
    'MEM_NOTE': ('Used counts everything the system and the apps hold, also files kept in memory because they were used before. iOS gives those back when an app needs '
                 'memory, so a small free number is normal.',
                 '“已用”包括系统和 App 占用的全部内存，也包括用过后留在内存里的文件。App 需要内存时，iOS 会把这些文件占用的部分让出来，所以空闲数字小是正常的。',
                 '「已使用」包括系統和 App 佔用的全部記憶體，也包括用過後留在記憶體裡的檔案。App 需要記憶體時，iOS 會把這些檔案佔用的部分讓出來，所以閒置數字小是正常的。',
                 '「使用中」には、システムと App が使っているメモリのほか、一度使ってメモリに残っているファイルも含まれます。App がメモリを必要とすると iOS がその分を空けるので、空きが少なくても正常です。'),
    'RAM_SIZE': ('Size', '大小', '大小', 'サイズ'),
    'RAM_STANDARD': ('Standard, %d MB', '标准，%d MB', '標準，%d MB', '標準、%d MB'),
    'RAM_LARGE': ('Large, %d MB', '较大，%d MB', '較大，%d MB', '大、%d MB'),
    'RAM_NOTE': ('Used from the next restart on. If a start with the large size fails, the phone goes back to Standard by itself.',
                 '下次重启后生效。如果用较大内存启动失败，手机会自动回到标准大小。', '下次重新開機後生效。如果用較大記憶體開機失敗，手機會自動回到標準大小。',
                 '次の再起動から有効です。大きいサイズで起動できなかったときは、自動で標準に戻ります。'),
    'RAM_FAILED': ('The last start with the large size failed, so the phone uses Standard. Choose Large again to try once more.',
                   '上次用较大内存启动失败，手机现在使用标准大小。要再试一次，请重新选择“较大”。', '上次用較大記憶體開機失敗，手機現在使用標準大小。要再試一次，請重新選擇「較大」。',
                   '前回は大きいサイズで起動できなかったため、標準を使っています。もう一度試すには「大」を選び直してください。'),
    'TESTS': ('Test Features', '测试功能', '測試功能', 'テスト機能'),
    'TEST_NOTE': ('These may crash the phone. They are remembered when you turn the phone off normally. After a crash or a sudden loss of power, what you turned on is off again.',
                  '这些功能可能会让手机死机。正常关机后，会记住这些设置。如果死机或突然断电，您打开的功能下次会关闭。',
                  '這些功能可能會讓手機當機。正常關機後，會記住這些設定。如果當機或突然斷電，您開啟的功能下次會關閉。',
                  'これらは本体が停止する原因になることがあります。正常に電源を切ると設定は保存されます。停止したり電源が急に切れたりすると、オンにした機能は次回オフになります。'),
    'FAST_TOUCH': ('Faster Touch', '加快触控反应', '加快觸控反應', 'タッチの反応を速く'),
    'NOTE_HELD': ('The GPU is off because the phone did not shut down normally several times in a row. Turn it on to use it again.',
                  '手机连续几次没有正常关机，所以 GPU 已关闭。要再次使用，请打开开关。',
                  '手機連續幾次沒有正常關機，所以 GPU 已關閉。要再次使用，請開啟開關。',
                  '正常に電源が切れなかったことが続いたため、GPU はオフになっています。もう一度使うにはオンにしてください。'),
    'WHY_TITLE': ('Turned Off for Safety', '为了安全已关闭', '為了安全已關閉', '安全のためオフにしました'),
    'WHY_OK': ('OK', '好', '好', 'OK'),
    'WHY_CRASH': ('The phone did not shut down normally last time. Turned off: %@.', '上次手机没有正常关机。已关闭：%@。', '上次手機沒有正常關機。已關閉：%@。',
                  '前回、正常に電源が切れませんでした。オフにした機能：%@。'),
    'WHY_CRASHES': ('The phone did not shut down normally several times in a row. Turned off: %@.', '手机连续几次没有正常关机。已关闭：%@。', '手機連續幾次沒有正常關機。已關閉：%@。',
                    '正常に電源が切れなかったことが続きました。オフにした機能：%@。'),
    'WHY_BOARD': ('The home screen crashed last time while a test feature was in use. Turned off: %@.', '上次使用测试功能时，主屏幕发生了错误。已关闭：%@。',
                  '上次使用測試功能時，主畫面發生了錯誤。已關閉：%@。', '前回、テスト機能の使用中にホーム画面でエラーが起きました。オフにした機能：%@。'),
    'WHY_NO_RECORD': ('HD2SAVE.BIN on the memory card cannot be written, so the GPU and the test features stay off.', '无法写入存储卡上的 HD2SAVE.BIN，所以 GPU 和测试功能保持关闭。',
                      '無法寫入記憶卡上的 HD2SAVE.BIN，所以 GPU 和測試功能保持關閉。', 'メモリカードの HD2SAVE.BIN に書き込めないため、GPU とテスト機能はオフのままです。'),
    'STANDBY': ('Standby Saving', '待机省电', '待機省電', '待機中の省電力'),
    'OFF': ('Off', '关', '關', 'オフ'),
    'LOW': ('Low', '低', '低', '低'),
    'MEDIUM': ('Medium', '中', '中', '中'),
    'HIGH': ('High', '高', '高', '高'),
    'SCREEN_OFF': ('Faster Screen Off', '加快关屏', '加快關閉螢幕', '画面をすばやく消す'),
    'SMOOTHER': ('Faster Picture (Test)', '更流畅的画面（测试）', '更流暢的畫面（測試）', 'なめらかな表示（テスト）'),
    'USB_PHOTOS': ('Photos on the PC (Test)', '电脑读取照片（测试）', '電腦讀取照片（測試）', 'パソコンで写真を見る（テスト）'),
    'USB_NOTE': ('Test function, may crash the phone. The PC connection restarts briefly. Files from the PC are lost after a restart. '
                 'If the PC does not find the phone, turn this off and plug the cable in again.',
                 '测试功能，可能会让手机死机。电脑连接会短暂断开再重连。从电脑传入的文件重启后会丢失。如果电脑找不到手机，请关闭此开关并重新插线。',
                 '測試功能，可能會讓手機當機。電腦連線會短暫中斷再重連。從電腦傳入的檔案重新開機後會遺失。如果電腦找不到手機，請關閉此開關並重新插線。',
                 'テスト機能です。本体が停止することがあります。パソコンとの接続が一度切れてつながり直します。パソコンから送ったファイルは再起動すると消えます。'
                 '本体が見つからないときは、オフにしてケーブルを差し直してください。'),
    'USB_NO_PC': ('No PC program found. Turn this off and on to try again.', '没有找到电脑程序。请关闭再打开此开关重试。',
                  '找不到電腦程式。請關閉再開啟此開關重試。', 'パソコンのソフトが見つかりません。オフにしてからもう一度オンにしてください。'),
    'USB_NO_MEMORY': ('Not enough memory. Close some apps, then turn this off and on.', '内存不足。请关闭一些应用，然后关闭再打开此开关。',
                      '記憶體不足。請關閉一些應用程式，然後關閉再開啟此開關。', 'メモリが足りません。App をいくつか終了し、オフにしてからもう一度オンにしてください。'),
}
from check_texts import CHECK  # noqa: E402
assert not set(CHECK) & set(NEW)
NEW.update(CHECK)
from cell_texts import CELL  # noqa: E402
assert not set(CELL) & set(NEW)
NEW.update(CELL)
WIFILOC = {'WIFILOC': ('Wi-Fi Location', 'Wi-Fi \u5b9a\u4f4d', 'Wi-Fi \u5b9a\u4f4d', 'Wi-Fi \u4f4d\u7f6e\u60c5\u5831'), 'WIFILOC_NOTE': ('On: when an app asks where you are, the hardware addresses of the Wi-Fi networks nearby are sent to Apple, and Apple answers with an approximate position. It also works indoors. Location Services has to be on and Wi-Fi connected. Off: nothing is sent.', '\u6253\u5f00\uff1aApp \u9700\u8981\u4f4d\u7f6e\u65f6\uff0c\u4f1a\u628a\u9644\u8fd1 Wi-Fi \u7f51\u7edc\u7684\u786c\u4ef6\u5730\u5740\u53d1\u9001\u7ed9 Apple\uff0c\u7531 Apple \u8fd4\u56de\u5927\u6982\u4f4d\u7f6e\uff0c\u5ba4\u5185\u4e5f\u80fd\u7528\u3002\u9700\u8981\u6253\u5f00\u5b9a\u4f4d\u670d\u52a1\u5e76\u8fde\u63a5 Wi-Fi\u3002\u5173\u95ed\uff1a\u4e0d\u4f1a\u53d1\u9001\u4efb\u4f55\u5185\u5bb9\u3002', '\u958b\u555f\uff1aApp \u9700\u8981\u4f4d\u7f6e\u6642\uff0c\u6703\u628a\u9644\u8fd1 Wi-Fi \u7db2\u8def\u7684\u786c\u9ad4\u4f4d\u5740\u50b3\u9001\u7d66 Apple\uff0c\u7531 Apple \u50b3\u56de\u5927\u6982\u4f4d\u7f6e\uff0c\u5ba4\u5167\u4e5f\u80fd\u7528\u3002\u9700\u8981\u958b\u555f\u5b9a\u4f4d\u670d\u52d9\u4e26\u9023\u63a5 Wi-Fi\u3002\u95dc\u9589\uff1a\u4e0d\u6703\u50b3\u9001\u4efb\u4f55\u5167\u5bb9\u3002', '\u30aa\u30f3\uff1aApp \u304c\u4f4d\u7f6e\u3092\u6c42\u3081\u308b\u3068\u3001\u8fd1\u304f\u306e Wi-Fi \u30cd\u30c3\u30c8\u30ef\u30fc\u30af\u306e\u30cf\u30fc\u30c9\u30a6\u30a7\u30a2\u30a2\u30c9\u30ec\u30b9\u3092 Apple \u306b\u9001\u4fe1\u3057\u3001Apple \u304b\u3089\u304a\u304a\u3088\u305d\u306e\u4f4d\u7f6e\u3092\u53d7\u3051\u53d6\u308a\u307e\u3059\u3002\u5c4b\u5185\u3067\u3082\u4f7f\u3048\u307e\u3059\u3002\u4f4d\u7f6e\u60c5\u5831\u30b5\u30fc\u30d3\u30b9\u3068 Wi-Fi \u63a5\u7d9a\u304c\u5fc5\u8981\u3067\u3059\u3002\u30aa\u30d5\uff1a\u4f55\u3082\u9001\u4fe1\u3057\u307e\u305b\u3093\u3002')}
assert not set(WIFILOC) & set(NEW)
NEW.update(WIFILOC)
from common_texts import CHANGED, COMMON  # noqa: E402
assert set(COMMON) & set(NEW) == CHANGED
NEW.update(COMMON)
from bundle_texts import BUNDLE  # noqa: E402
assert not set(BUNDLE) & set(NEW)
NEW.update(BUNDLE)
from camera_texts import CAMERA  # noqa: E402
assert not set(CAMERA) & set(NEW)
NEW.update(CAMERA)
from fm_texts import FM  # noqa: E402
assert not set(FM) & set(NEW)
NEW.update(FM)
LANGUAGES = ('English', 'zh_CN', 'zh_TW', 'Japanese')
KEYS = b6.KEYS + tuple(NEW)
old = dict(b6.TEXTS, Japanese=OLD_JAPANESE)
TEXTS = {lang: tuple(old[lang]) + tuple(t[i] for t in NEW.values()) for i, lang in enumerate(LANGUAGES)}
TABLES = {lang: dict(zip(KEYS, t)) for lang, t in TEXTS.items()}
assert len(set(KEYS)) == len(KEYS) and all(len(t) == len(KEYS) and all(t) for t in TEXTS.values()) and all(len(t) == 4 for t in NEW.values())
for key in KEYS:                                       # a wrong %-place would crash the page
    assert len({tuple(re.findall('%.', t[key])) for t in TABLES.values()}) == 1, key
