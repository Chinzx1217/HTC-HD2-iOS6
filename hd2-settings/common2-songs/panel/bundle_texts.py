"""Texts of the flicker switch: English, simplified, traditional Chinese, Japanese. It is not proven yet that it helps: the note says "tries"."""
BUNDLE = {
    'FLICKER': ('No Flicker (Test)', '画面不闪烁（测试）', '畫面不閃爍（測試）', 'ちらつきなし（テスト）'),
    'FLICKER_NOTE': ('Test: off again after a restart. Tries to stop the flicker of Faster Picture. The phone may stand still with it. '
                     'Then hold the power key for about 10 seconds, or take the battery out for a moment.',
                     '测试：重启后会自动关闭。尝试消除“更流畅的画面”的闪烁。手机可能会卡住不动。这时请按住电源键约 10 秒，或把电池取出一下再装回。',
                     '測試：重新開機後會自動關閉。嘗試消除「更流暢的畫面」的閃爍。手機可能會卡住不動。這時請按住電源鍵約 10 秒，或把電池取出一下再裝回。',
                     'テスト：再起動するとオフに戻ります。「なめらかな表示」のちらつきを抑えることを試みます。本体が動かなくなることがあります。'
                     'そのときは電源キーを約 10 秒押し続けるか、バッテリーを一度外してください。'),
    'FLICKER_NOTE_KEPT': ('Tries to stop the flicker of Faster Picture. Stays on until you turn it off here. The phone may stand still with it. '
                          'Then hold the power key for about 10 seconds, or take the battery out for a moment.',
                          '尝试消除“更流畅的画面”的闪烁。会一直保持打开，直到你在这里关闭。手机可能会卡住不动。这时请按住电源键约 10 秒，或把电池取出一下再装回。',
                          '嘗試消除「更流暢的畫面」的閃爍。會一直保持開啟，直到你在這裡關閉。手機可能會卡住不動。這時請按住電源鍵約 10 秒，或把電池取出一下再裝回。',
                          '「なめらかな表示」のちらつきを抑えることを試みます。ここでオフにするまでオンのままです。本体が動かなくなることがあります。'
                          'そのときは電源キーを約 10 秒押し続けるか、バッテリーを一度外してください。'),
    'FLICKER_NEEDS': ('Turn on Faster Picture first.', '请先打开“更流畅的画面”。', '請先開啟「更流暢的畫面」。', '先に「なめらかな表示」をオンにしてください。'),
    'FLICKER_IN_USE': ('In use now.', '正在使用。', '正在使用。', '現在使用中です。'),
    'FLICKER_NOT_NOW': ('It did not go on just now. Please try again.', '刚才没有打开，请再试一次。', '剛才沒有開啟，請再試一次。', '今はオンにできませんでした。もう一度試してください。'),
    'FLICKER_FAILED': ('The memory test failed. It can be tried again after a restart.', '内存测试没有通过。重启后可以再试。', '記憶體測試沒有通過。重新開機後可以再試。',
                       'メモリのテストに失敗しました。再起動すると、もう一度試せます。'),
    'SOON': ('Not Available Yet', '还不能使用', '還不能使用', 'まだ使えません'),
    'SOON_NOTE': ('Not finished, or not switched on in this version.', '还没完成，或在这个版本里没有启用。', '還沒完成，或在這個版本裡沒有啟用。', '未完成、またはこのバージョンでは有効になっていません。'),
    'SOON_SIM_NOTE': ('SIM card, calls and mobile data are not finished. They stay off, because asking the modem can stop Wi-Fi, Bluetooth and sound.',
                      'SIM 卡、电话和移动数据还没完成。它们保持关闭，因为查询基带可能让 Wi-Fi、蓝牙和声音停止。',
                      'SIM 卡、電話和行動數據還沒完成。它們保持關閉，因為查詢基頻可能讓 Wi-Fi、藍牙和聲音停止。',
                      'SIM カード、通話、モバイルデータは未完成です。モデムに問い合わせると Wi-Fi、Bluetooth、音が止まることがあるため、オフのままにしています。'),
}
