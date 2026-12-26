# platform/ethernet

有線 LAN 固有のコードを置く場所。**今はコードがない。**

- 通信ドライバは Zephyr 側にある
- IP アドレスの設定（固定 IP、DHCP）は Wi-Fi と共通で、`../mros_z-platform.cpp` にある
- 有線 LAN だけに必要な処理ができたら、ここに追加する
- 配線の違い（W5500 など）はコードではないので、ここには置かない。devicetree の overlay が要るため、置き場所は対応するときに決める

全体の考え方は [docs/architecture.md](../../docs/architecture.md) を参照。
