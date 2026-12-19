# ESP32 八合一遊戲機接線圖

依板上標示的 GPIO 編號接線。此圖是電氣連接示意，線條位置不代表排針的實體排列。接線時先切斷 USB 電源。

```mermaid
flowchart LR
  subgraph ESP["NodeMCU-32S"]
    V5["5V / VIN"]
    V3["3V3"]
    GND["GND"]
    G14["GPIO14"]
    G22["GPIO22"]
    G21["GPIO21"]
    G23["GPIO23"]
    G18["GPIO18"]
    G19["GPIO19"]
    G34["GPIO34"]
    G35["GPIO35"]
    G25["GPIO25"]
    G26["GPIO26"]
    G27["GPIO27"]
    G33["GPIO33"]
    G13["GPIO13"]
    G32["GPIO32"]
    G17["GPIO17"]
  end

  subgraph LCD["MSP4031 / ST7796S 螢幕"]
    LCDV["VCC"]
    LCDG["GND"]
    CS["LCD_CS"]
    RST["LCD_RST"]
    RS["LCD_RS / DC"]
    MOSI["SDI / MOSI"]
    SCK["SCK"]
    MISO["SDO / MISO<br/>選接"]
  end

  subgraph JOY["類比搖桿"]
    JV["VCC"]
    JG["GND"]
    JX["VRx"]
    JY["VRy"]
    JSW["SW"]
  end

  subgraph BTN["按鈕"]
    A["紅 A<br/>按下時接地"]
    B["綠 B<br/>按下時接地"]
    C["藍 C<br/>按下時接地"]
  end

  subgraph BUZ["低電流壓電式無源蜂鳴器"]
    BP["正端 +"]
    BN["負端 −"]
  end

  subgraph OLED["預留 I²C OLED"]
    OV["VCC<br/>3.3V 模組"]
    OG["GND"]
    OSDA["SDA"]
    OSCL["SCL"]
  end

  V5 --- LCDV
  GND --- LCDG
  G14 --- CS
  G22 --- RST
  G21 --- RS
  G23 --- MOSI
  G18 --- SCK
  G19 -.-> MISO

  V3 --- JV
  GND --- JG
  G34 --- JX
  G35 --- JY
  G25 --- JSW

  G26 --- A
  G27 --- B
  G33 --- C
  A --- GND
  B --- GND
  C --- GND

  G13 --- BP
  BN --- GND

  V3 -.-> OV
  GND -.-> OG
  G32 -.-> OSDA
  G17 -.-> OSCL
```

實線是本專案使用的接線。虛線是選接的螢幕 MISO 與預留 OLED 接線。螢幕寫入模式不需要 MISO，若不接它，GPIO19 保持空置即可。OLED 尚未由遊戲程式初始化。

## 螢幕未使用腳位

MSP4031 的 `LED` 留空，使用模組預設背光。`CTP_SCL`、`CTP_RST`、`CTP_SDA`、`CTP_INT` 不接，因為本專案不使用觸控。`SD_CS` 留空，因為不使用 microSD。原版 MSP4031 手冊列有 SD_CS 板載上拉。若使用其他版本，請先確認其板載上拉與供電規格。

## 供電與按鈕

- MSP4031 VCC 接開發板的 5V/VIN，搖桿和預留的 3.3V OLED 模組接 3V3。所有模組共地。
- ESP32 的 GPIO 和搖桿類比輸入只接受 3.3V 邏輯。不要把 5V 直接接到 GPIO、搖桿輸出或 3.3V OLED 訊號腳。
- 按鈕 A、B、C 各有一端接指定 GPIO，另一端接 GND。程式使用內部上拉，按下時讀到 LOW。四腳按鈕需確認哪兩腳在按下時才接通。
- 搖桿 SW 接 GPIO25，搖桿模組的 GND 接共地。程式對 SW 啟用內部上拉，按下時讀到 LOW。
- 圖示直接接 GPIO13 的方式僅適用於低電流壓電式無源蜂鳴器。電磁式或規格不明的蜂鳴器應使用電晶體驅動，電磁式另需續流二極體。

MSP4031 原廠資料可參考 [LCDWIKI MSP4030/MSP4031 使用手冊](https://www.lcdwiki.com/res/MSP4030_MSP4031/4.0inch_SPI_Module_MSP4030_MSP4031_User_Manual_EN.pdf)。
