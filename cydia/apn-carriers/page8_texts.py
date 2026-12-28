"""Page 8, only prepared: English, simplified, traditional Chinese, Japanese. Goes into extra_texts.py with an edits module like battery_edits.py.
App Switcher: key AppSwitcher, 0 / 1 (apps, X:\\home1228\\switcher\\src\\switcher.h). Lock rows: LockSeconds, LockAnimation (web, lib8). Used by page8_edits.py. A row is shown only when the library says it knows it."""
PAGE8 = {
    'EXTRA_SWITCHER': ('App Switcher', '应用切换器', 'App 切換器', 'Appスイッチャー'),
    'EXTRA_SWITCHER_OLD': ('Original (iOS 6)', '原版 (iOS 6)', '原版 (iOS 6)', 'オリジナル (iOS 6)'),
    'EXTRA_SWITCHER_CARDS': ('Previews', '预览', '預覽', 'プレビュー'),
    'EXTRA_SWITCHER_NOTE': ('Original: the row of icons of iOS 6. Previews: a picture of each open app.', '原版：iOS 6 的一排图标。预览：显示每个已打开 App 的画面。',
                            '原版：iOS 6 的一排圖像。預覽：顯示每個已開啟 App 的畫面。', 'オリジナル：iOS 6 のアイコン列。プレビュー：開いている App の画面を表示します。'),
    'EXTRA_LOCK_ANIMATION': ('Screen-Off Animation', '关屏动画', '關閉螢幕動畫', '画面オフのアニメーション'),
    'EXTRA_LOCK_ANIMATION_OLD': ('Original (iOS 6)', '原版 (iOS 6)', '原版 (iOS 6)', 'オリジナル (iOS 6)'),
    'EXTRA_LOCK_ANIMATION_TV': ('Android 4.4 (AOSP)', 'Android 4.4 (AOSP)', 'Android 4.4 (AOSP)', 'Android 4.4 (AOSP)'),
    'EXTRA_LOCK_SECONDS': ('Seconds on Lock Screen', '锁屏显示秒数', '鎖定畫面顯示秒數', 'ロック画面に秒を表示'),
}
