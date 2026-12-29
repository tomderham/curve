# सेटिंग्स संदर्भ

Settings मेनू [मेनू बार पैनल](menu-bar-panel.md) के ऊपर दाईं ओर का गियर है, और एडिटर के ऊपर बाईं ओर Curve के मेनू का Settings सबमेनू भी।

| आइटम | यह क्या करता है |
|---|---|
| Audio Settings... | ऑडियो और MIDI डिवाइस चुनें। [ऑडियो सेटिंग्स और डिवाइस](audio-settings.md) देखें। |
| Plug-in Manager | प्लग-इन स्कैन और मैनेज करें। [शुरुआत करना](getting-started.md) देखें। |
| Preferences... | Preferences विंडो खोलता है, नीचे देखें। |
| Restore Window Layout | पैनल के मेनू में। प्रीसेट की प्लग-इन विंडो को वापस वैसे रखता है जैसे उसके लेआउट में हैं। [विंडो लेआउट](editor.md) देखें। |
| Lock Plug-in Windows for This Preset | पैनल के मेनू में। प्रीसेट की प्लग-इन विंडो को उनकी जगह पर लॉक करता है। [प्लग-इन विंडो](editor.md) देखें। |
| Curve Help | यह गाइड खोलता है। |
| Curve Forum | आपके ब्राउज़र में Curve Forum खोलता है, जहाँ आप मदद माँग सकते हैं, प्रीसेट शेयर कर सकते हैं और सुझाव दे सकते हैं। |
| About Curve | वर्शन और लाइसेंस का विवरण दिखाता है। |
| Quit Curve | Curve को बंद करता है और उसकी ऑडियो प्रोसेसिंग रोकता है। |

## प्राथमिकताएँ (Preferences)

Preferences विंडो में पाँच टैब हैं। Curve का उपयोग करते समय यह खुली रह सकती है।

### सामान्य (General)

| आइटम | यह क्या करता है | डिफ़ॉल्ट |
|---|---|---|
| Open at Login | आपके लॉग इन करने पर Curve शुरू करता है। | |
| Prevent macOS from automatically sleeping | Curve का ऑडियो चलते समय आपके Mac को निष्क्रियता के कारण स्लीप में जाने से रोकता है। | बंद |
| Release audio interface when idle | 5 सेकंड की चुप्पी के बाद इंटरफ़ेस छोड़ देता है, ताकि आपका प्रीसेट वर्चुअल ऑडियो इनपुट का उपयोग करे तब भी AirPods अपने आप स्विच हो सकें। [ऑडियो सेटिंग्स](audio-settings.md) देखें। | बंद |
| Protect against sudden loud output | ऑडियो रुकने के ठीक बाद, Curve के आउटपुट को लगभग पहले जितनी तेज़ आवाज़ पर रोके रखता है, और अगर वह फ़ीडबैक की तरह बहुत ज़्यादा तेज़ बना रहे, तो उसे थोड़ी देर के लिए म्यूट कर देता है। यह हर आवाज़ को तुरंत नहीं रोक सकता, इसलिए वॉल्यूम ठीक रखें, ख़ासकर हेडफ़ोन पर। | चालू |
| Show plug-in windows on all Spaces | प्लग-इन विंडो को सिर्फ़ उनके अपने Space के बजाय हर Space पर दिखाता है। | बंद |
| Show Dock Icon | Never, While a Window Is Open, या Always। While a Window Is Open में एडिटर और प्लग-इन विंडो शामिल हैं, छिपी हुई विंडो भी। Dock आइकन होने पर Curve, Command-Tab स्विचर में भी होता है, और आइकन पर क्लिक करने से उसकी प्लग-इन विंडो सामने आती हैं, छिपी हों तो दिखती हैं, और एडिटर खुला हो तो वह भी। यदि कोई विंडो खुली नहीं है, तो यह एडिटर खोलता है। मेनू बार पैनल के नीचे वाले एडिटर और प्लग-इन विंडो बटन के लिए आइकन पर राइट-क्लिक करें। | While a Window Is Open |
| Multi-Core Processing | Automatic या Off। जब कोई प्रीसेट भारी हो, तो Automatic अलग-अलग ब्रांच पर मौजूद प्लग-इन को एक ही समय पर, दूसरे कोर पर प्रोसेस करता है: उदाहरण के लिए, अपने अलग इफ़ेक्ट वाले इंस्ट्रूमेंट। चेन में एक के बाद एक लगे प्लग-इन अब भी एक कोर पर बारी-बारी से चलते हैं। Off सब कुछ एक कोर पर प्रोसेस करता है। [देखें कि हर नोड कितना लेता है](editor.md) देखें। | Automatic |
| When a preset's plug-in windows are locked: Title bars show | Only the Name: हर लॉक की गई विंडो का टाइटल बार बिना बटनों के उसका नाम दिखाता है, ताकि विंडो वैसी ही रहें जैसी जमाई गई थीं। Nothing: लॉक की गई प्लग-इन विंडो सिर्फ़ प्लग-इन दिखाती हैं। [प्लग-इन विंडो](editor.md) देखें। | Only the Name |
| When a preset's plug-in windows are locked: Show a backdrop behind them | लॉक की गई प्लग-इन विंडो के पीछे डेस्कटॉप को ढक देता है। | चालू |
| Unsaved changes to current preset: Save when Curve quits and restore on re-open | लोड किए गए प्रीसेट के बिना सेव किए बदलाव, प्लग-इन सेटिंग्स सहित, रखता है, और अगली बार Curve खुलने पर उन्हें वापस लाता है। जब तक आप प्रीसेट फ़ाइल सेव नहीं करते, वह नहीं बदलती, और कोई दूसरा प्रीसेट लोड होने पर बदलाव हटा दिए जाते हैं। यदि Curve ठीक से बंद नहीं हुआ था, उससे कोई दूसरा प्रीसेट खोलने को कहा गया था, या उपयोग में मौजूद इंटरफ़ेस का डिफ़ॉल्ट प्रीसेट अलग है, तो वापस लाने से पहले Curve पूछता है। | चालू |
| Unsaved changes to current preset: Save backup every 5 minutes and restore on re-open after unexpected quit | Curve चलते समय भी उन्हें सेव करता है, ताकि क्रैश के बाद उन्हें वापस लाया जा सके। कुछ प्लग-इन अपनी सेटिंग्स सेव होते समय थोड़ी देर के लिए अपना ऑडियो रोक देते हैं। | बंद |
| Auto-Check for App Updates | नए वर्शन की अपने आप जाँच करता है। | चालू |
| Check for Updates... | अभी नए वर्शन की जाँच करता है। | |
| Record audio diagnostics for 24 hours | ऑडियो कैसे चल रहा है इसका लॉग रखता है, ताकि चटक, रुकावट या लेटेंसी का कारण ढूँढने में मदद मिले। 24 घंटे बाद अपने आप बंद हो जाता है। Show Log in Finder फ़ाइल दिखाता है। [समस्या निवारण](troubleshooting.md) देखें। | बंद |

### मेनू बार (Menu Bar)

| आइटम | यह क्या करता है | डिफ़ॉल्ट |
|---|---|---|
| Use legacy menu | मेनू बार आइकन पर क्लिक करने से पैनल के बजाय Curve का मेनू खुलता है। | बंद |
| Menu Bar Panel Shows | पैनल कौन से सेक्शन दिखाए: Tools, Plug-ins, Output controls, Output volume, Output level meter, और Tempo and transport। | Tools, और Tempo and transport को छोड़कर सभी |
| Panel Background | Frosted (same as macOS menus), Liquid Glass, जो System Settings > Appearance में Liquid Glass सेटिंग का पालन करता है, या Solid। | Frosted |
| Panel Appearance | Follow System, Light या Dark। | Follow System |

[मेनू बार पैनल](menu-bar-panel.md) देखें।

### फ़ाइलें (Files)

| आइटम | यह क्या करता है | डिफ़ॉल्ट |
|---|---|---|
| Recordings | Audio Recorder रिकॉर्डिंग कहाँ सेव करता है, और Looper सबसे पहले लूप कहाँ सेव करने का सुझाव देता है। | Desktop |
| Scores | स्कोर खोलते समय Score Viewer सबसे पहले कहाँ देखता है। | Documents |
| Backing Tracks | ट्रैक जोड़ते समय Player सबसे पहले कहाँ देखता है। | Music |
| Impulse Responses | IR खोलते समय IR Loader सबसे पहले कहाँ देखता है, और जब कोई IR खुला न हो तो यह किन IR में आगे-पीछे जाता है। | Documents |
| NAM Models | मॉडल खोलते समय NAM Loader सबसे पहले कहाँ देखता है, और जब कोई मॉडल खुला न हो तो यह किन मॉडल में आगे-पीछे जाता है। | Documents |

कोई फ़ोल्डर चुनने के लिए Choose... पर क्लिक करें। यदि चुना गया फ़ोल्डर अब मौजूद नहीं है, तो Curve डिफ़ॉल्ट का उपयोग करता है। [Curve Plug-ins](curve-plugins.md) देखें।

### कीबोर्ड (Keyboard)

| आइटम | यह क्या करता है | डिफ़ॉल्ट |
|---|---|---|
| Volume Keys | कीबोर्ड की वॉल्यूम कीज़ को Curve का आउटपुट वॉल्यूम, या सिर्फ़ Interface Loopback (In) का वॉल्यूम, सेट करने देता है, उन इंटरफ़ेस के लिए जिनका अपना वॉल्यूम कंट्रोल नहीं है। [कीबोर्ड शॉर्टकट](keyboard-shortcuts.md) देखें। | बंद |
| Show Volume Overlay | जब वॉल्यूम कीज़ Curve का वॉल्यूम बदलती हैं, तो उसे मेनू बार में Sound आइकन के नीचे दिखाता है। | चालू |
| Global Menu Shortcut | ऐसा की कॉम्बिनेशन सेट करता है जो कहीं से भी मेनू बार पैनल खोलता है। [कीबोर्ड शॉर्टकट](keyboard-shortcuts.md) देखें। | बंद |
| Plug-in Windows Shortcut | ऐसा की कॉम्बिनेशन सेट करता है जो कहीं से भी प्रीसेट की प्लग-इन विंडो दिखाता या छिपाता है। | बंद |
| Window Layout Shortcut | ऐसा की कॉम्बिनेशन सेट करता है जो कहीं से भी प्रीसेट की प्लग-इन विंडो को वापस वैसे रखता है जैसे उसके विंडो लेआउट में हैं। | बंद |
| Preset Keys | पैनल या Curve का मेनू खुला होने पर हर प्रीसेट को चुनने वाली की देखने, और प्रीसेट को उनकी अपनी की देने के लिए Keys... पर क्लिक करें। [कीबोर्ड शॉर्टकट](keyboard-shortcuts.md) देखें। | ऑटोमैटिक |

### MIDI

| आइटम | यह क्या करता है | डिफ़ॉल्ट |
|---|---|---|
| Program Change Selects Preset | कंट्रोलर से आने वाले प्रोग्राम चेंज प्रीसेट लोड करते हैं। [MIDI कंट्रोल](midi-control.md) देखें। | बंद |
| Program Numbers... | प्रीसेट को उनके अपने प्रोग्राम नंबर देता है। | ऑटोमैटिक |
| Next Preset Control, Previous Preset Control | कंट्रोलर पर ऐसे बटन जो प्रीसेट में एक-एक करके आगे-पीछे जाते हैं। | |
| Clear Preset Controls | इन दोनों बटन असाइनमेंट को हटाता है। | |
| Show/Hide Windows, Restore Layout, Mono, Dim, Mute Output | कंट्रोलर पर ऐसे बटन जो प्लग-इन विंडो दिखाते या छिपाते हैं, उन्हें वापस वैसे रखते हैं जैसे विंडो लेआउट में हैं, या Curve के आउटपुट स्विच बदलते हैं। [पूरे ऐप के कंट्रोल](midi-control.md) देखें। | |
| Next Master, Previous Master | कंट्रोलर पर ऐसे बटन जो अगले या पिछले [मास्टर प्रीसेट](master.md) पर स्विच करते हैं। | |

लोड किए गए प्रीसेट की अपनी MIDI मैपिंग एडिटर के मेनू में MIDI Mappings... में हैं। देखें [MIDI कंट्रोल](midi-control.md)।
