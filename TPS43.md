# Soa39mini　左右TPS43／Nickey配列
左右の各XIAO nRF52840 **Plus** に TPS43-201A-S を1枚ずつ接続する。右がUSB／Bluetoothを担当する中央、左がBLEでキーとパッド入力を送る子機。左右とも各自のI²Cバスのアドレスは7ビットで0x74、100 kHz。片側のパッドをもう一方のXIAOまで配線する必要はない。

## 配線

![XIAO Plusの表側とTPS43の配線](wiring_front.png)

| TPS43のJ1 | 信号 | それぞれのXIAO Plus（表面を手前、USB-Cが上） |
|---|---|---|
| 1 | RDY | P1.05、D9とD8の間の小パッド、ランド22。アクティブHigh |
| 2 | NRST | 未接続。TPS43内蔵のプルアップを使用 |
| 3 | GND | GND |
| 4 | VDDHI | 3V3 |
| 5 | SCL | P1.03、D8とD7の間の小パッド、ランド21 |
| 6 | SDA | P1.07、D10とD9の間の小パッド、ランド23 |

6極のピッチ変換FPCは向きで並びが反転するため、左右ともTPS43のJ1番号で照合する。SDA・SCLにプルアップがなければ各信号とそのXIAOの3V3の間に4.7 kΩを各1本。旧TTP223の出力線はP1.03から外す。電池やUSBを外して導通を確認する。ボールセンサーは基板上に残せる。PMW3610のSPI0とTTP223の仮想キーはファームウェアで無効にし、I²C0をTPS43に割り当てた。LEDのSPI1と、元の電池監視は引き続き使用する。

## 配列
| レイヤー | 呼び出し・主な割当 |
|---|---|
| 0 通常 | 上3段はNickeyのQWERTY。Zと／は長押しで左右Shift、コンマ・ピリオド・マイナスの保持動作も指定ブランチどおり |
| 1 数字・記号・精密操作 | 右Enter長押し。最上段1～0、左2・3段F1～F10、右は記号。右パッドのXYを3/10から1/10、スクロールを1/48から1/120に変更 |
| 2 ナビゲーション | 左Space長押し。Q/W/E/RはPage Up/Home/↑/End、A/S/D/FはPage Down/←/↓/→ |
| 3 システム | 左Ctrl＋Space＋Backspaceで入る。Pで戻る。SでUSB/BLE切替。Qで現在のBT登録消去、Aで全消去、W/E/R/Tと左最下段の一番外のキーでBTプロファイル0～4、ZでStudio解除 |
| 4 Drag | 指定ブランチと同じ全キー透過の定義。参照先ドライバーの自動レイヤー番号は既定の−1。ドラッグロックはレイヤー切替から独立して働く |

左右端を含む実キーは左20／右19。左最下段を左から読むと「通常は透過（SystemではBT4）・透過・左Ctrl・Space／長押し2・Backspace」。右最下段は「Caps Lock／長押し右Command・Enter／長押し1・右Alt・透過」。Nickeyの44論理位置にある透過の空き位置を除き、アクションのある位置はすべて39キーに収めた。左3親指のSystemコンボ、左右のbootloaderコンボの80 ms、LTのbalanced・quick-tap 300 ms、MTのbalanced・quick-tap 0 msも移植。

| 同時押し | 出力 |
|---|---|
| Q＋W、A＋S | Esc、Tab |
| D＋F、F＋G | 左丸括弧、右丸括弧 |
| Z＋X、X＋C、C＋V、V＋B、O＋P | Ctrl＋Altと、順にD、F、G、Enter、T |
| ピリオド＋スラッシュ | 右Shift＋右Command＋4 |
| T＋G＋B＋左Ctrl | 左のブートローダー。左右が接続された状態で使用 |
| Y＋H＋N＋右Alt | 右のブートローダー |

## ジェスチャー
| 操作 | 左 | 右 |
|---|---|---|
| 1本指移動 | 通常の移動は無出力。時計回り／反時計回りで音量＋／－、45°単位 | ポインター移動 |
| 1本指タップ | 左クリック | 左クリック |
| 1本指静止長押し | 長押しドラッグは無効 | 600 msで左ドラッグ、離してもロック。タップで解除。タップ後再タッチのドラッグも元設定どおり |
| 2本指タップ | 中クリック | 右クリック。2本指のタップ後再タッチで保持する設定も継承 |
| 2本指上下 | 上はCtrl＋Shift＋Tab、下はCtrl＋Tab | 縦スクロール |
| 2本指左右 | 左はブラウザの戻る、右は進む | 横スクロール |
| 2本指ピンチ | 無効 | MB5を押しながら縦ホイール。解釈はホスト側の設定による |
| 3本指タップ | 割当なし | Command＋L（参照設定でLaunchpad用に使用） |
| 3本指左右 | 割当なし | Ctrl＋←／→ |
| 3本指上下 | 割当なし | 上下ともCtrl＋↑ |

右のカーソル・スクロール慣性はともに無効。左右独立なので、右でカーソルを動かしながら左で別の操作ができる。右の三本指タップとピンチはNickeyと同じHID出力で、OS側で割り当てているショートカットやユーティリティも同じ設定が必要。

## 取り付けと動作確認
L用UF2を左、R用UF2を右のブートローダーにコピーする。Studioに以前のキー変更が保存されている場合は、Studioのキーマップを既定に戻して新配列を確認する。通常更新でsettings_resetは使わない。
最初は右の1本指を右・上へ、左の2本指を左・上へ動かし、画面方向と表の動作を照合する。FPCの出し方によってモジュールが回転している場合は、該当側のoverlayで `&tps { swap-xy; invert-x; };` のように必要な軸変換のみ指定する。軸設定はカーソル、ピンチ、円、スワイプに共通。
生の接触座標を読み、固定したNickeyのジェスチャー判定を左右別々の設定で実行する。センサーのフィルタ、検出面積、走査周期による感触の差は残る。実機ではドラッグロックの解除、ピンチ後のMB5解放、左右同時入力、スリープ復帰も確認する。

[Nickeyのキー設定](https://github.com/akeos-ppp/zmk-config-nickey44a/blob/c8d431d118da59186adafb69a59cd0329373df00/config/nickey44a.keymap) ／ [左右のジェスチャー割当](https://github.com/akeos-ppp/zmk-config-nickey44a/blob/c8d431d118da59186adafb69a59cd0329373df00/boards/shields/nickey44a/nickey44a_r.overlay) ／ [ジェスチャードライバー](https://github.com/akeos-ppp/zmk-driver-iqs9151/tree/64a15a088cd78c37714d01a34cdc9722550bc634) ／ [XIAO Plusの回路図・ピン図](https://wiki.seeedstudio.com/XIAO_BLE/) ／ [TPS43のJ1、表2.1](https://www.azoteq.com/wp-content/uploads/2023/11/proxsense_i2c_trackpad_datasheet_v1.05_v1.05.pdf) ／ [指定FPC](https://booth.pm/ja/items/8265223)
