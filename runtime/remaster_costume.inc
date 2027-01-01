// The remastered look, Amorette's other two costumes (included by remaster_round.inc): the ball gown and the maid.
//
// Her figure stays as the game moves it. What is painted on it gets a shape of its own on the triangles of the game:
//   - layers (KoLayer): lace, collars, ribbons, shoes, jewels stand above her body, inside a line along their edge
//   - zones (KoZone): folds as deep as they are painted, learned once from the picture (bright is raised); bows, aprons,
//     lace and leaves, which are flat cards in the game, get two sides and a belly between their outlines
// A new costume is a table of both. Picture coordinates: 256ths of the body, 128ths of the small pictures.

typedef struct { AmLayer l; int mat, inv, zone; float fade[4]; } KoLayer;  // mat: 0 as below; inv: what lies outside the line is raised; fade: v where it begins and ends; zone: only there (0: anywhere)
#define KO_L(t, r, p, m, i, z, a, b, c, d) { AM_L(t, r, p), m, i, z, { a, b, c, d } }
static const float ko_gown_collar_l[][2] = { { -9, 49.1f }, { 14.3f, 49.1f }, { 22.9f, 47.1f }, { 30, 42.9f }, { 35, 35.7f }, { 37.1f, 28.6f }, { 37.4f, -9 }, { 40.1f, -9 }, { 39.9f, 28.6f }, { 38.6f, 36.4f }, { 42.9f, 43.2f }, { 48.3f, 52.9f }, { 47.1f, 55.7f }, { 44.3f, 57 }, { 40, 56.1f }, { 36.1f, 53.2f }, { 35, 57.9f }, { 32.1f, 62.1f }, { 28.6f, 63.8f }, { 24.3f, 63 }, { 19.3f, 59.3f }, { 17.5f, 64.3f }, { 12.9f, 68.9f }, { 7.9f, 68.2f }, { 3.6f, 65.4f }, { 1.1f, 60.7f }, { -9, 57.1f } };
static const float ko_gown_collar_r[][2] = { { 98.9f, -9 }, { 99.1f, 30.7f }, { 101.4f, 35 }, { 107.1f, 38.6f }, { 115.7f, 41.4f }, { 134, 42.5f }, { 145, 42.6f }, { 145, 52.9f }, { 132.9f, 52.9f }, { 131.8f, 56.4f }, { 127.9f, 60.7f }, { 122.9f, 62 }, { 117.9f, 60.4f }, { 112.9f, 55 }, { 109.3f, 57.5f }, { 104.3f, 58.6f }, { 99.3f, 56.8f }, { 95.9f, 52.9f }, { 96.1f, -9 } };
static const float ko_gown_placket[][2] = { { 23, 58 }, { 45, 56 }, { 45.3f, 60.7f }, { 43.6f, 68.6f }, { 43.2f, 71.4f }, { 41.8f, 80 }, { 42.1f, 85.7f }, { 42.1f, 95 }, { 41.1f, 101.4f }, { 34.3f, 102.9f }, { 30, 112 }, { 22.5f, 112 }, { 22.8f, 80 } };
static const float ko_gown_pendant[][2] = { { 9.2f, 23.4f }, { 8.8f, 25.6f }, { 7.7f, 27.4f }, { 6.1f, 28.9f }, { 4, 29.6f }, { 1.8f, 29.6f }, { -0.2f, 28.9f }, { -1.9f, 27.4f }, { -3, 25.6f }, { -3.4f, 23.4f }, { -3, 21.2f }, { -1.9f, 19.4f }, { -0.3f, 17.9f }, { 1.8f, 17.2f }, { 4, 17.2f }, { 6, 17.9f }, { 7.7f, 19.4f }, { 8.8f, 21.2f } };
static const float ko_gown_ball[][2] = { { 4.8f, 9.1f }, { 4.4f, 10.2f }, { 3.5f, 10.9f }, { 2.3f, 10.9f }, { 1.4f, 10.2f }, { 1, 9.1f }, { 1.4f, 8 }, { 2.3f, 7.3f }, { 3.5f, 7.3f }, { 4.4f, 8 } };
static const float ko_gown_chain_a[][2] = { { 4.9f, 10.6f }, { 18.3f, 6.3f }, { 29, 3.4f }, { 37.4f, 1.1f }, { 36.6f, -1.5f }, { 28.2f, 0.8f }, { 17.5f, 3.7f }, { 4.1f, 8 } };
static const float ko_gown_chain_b[][2] = { { 100.4f, 0.5f }, { 113.7f, 6.9f }, { 123.7f, 11.3f }, { 139.4f, 18.1f }, { 140.6f, 15.5f }, { 124.9f, 8.7f }, { 114.9f, 4.3f }, { 101.6f, -2.1f } };
static const float ko_gown_chain_c[][2] = { { 55, 34.4f }, { 88, 34.4f }, { 88, 30.8f }, { 55, 30.8f } };
static const float ko_gown_band[][2] = { { 112, 220.9f }, { -9, 220.9f }, { -9, 243.4f }, { 0, 242.6f }, { 7.1f, 239.4f }, { 9.3f, 241.2f }, { 12, 242.8f }, { 14.6f, 243.4f }, { 16.8f, 243 }, { 19.3f, 241.5f }, { 21.9f, 239.4f }, { 24.1f, 241.2f }, { 26.7f, 242.8f }, { 29.3f, 243.4f }, { 31.4f, 243 }, { 33.9f, 241.5f }, { 36.4f, 239.4f }, { 38.6f, 241.2f }, { 41.1f, 242.8f }, { 43.6f, 243.4f }, { 45.8f, 243 }, { 48.3f, 241.5f }, { 50.9f, 239.4f }, { 53, 241.2f }, { 55.4f, 242.8f }, { 57.9f, 243.4f }, { 60.1f, 243 }, { 62.6f, 241.5f }, { 65.1f, 239.4f }, { 67.4f, 241.2f }, { 70.2f, 242.8f }, { 72.9f, 243.4f }, { 75.9f, 242.9f }, { 79.4f, 241.3f }, { 82.9f, 239 }, { 85.2f, 241 }, { 87.8f, 242.8f }, { 90.4f, 243.4f }, { 92.5f, 243 }, { 94.9f, 241.5f }, { 97.3f, 239.4f }, { 99.4f, 241 }, { 101.8f, 242.5f }, { 104.3f, 243 }, { 112, 241 } };
static const float ko_gown_rose0[][2] = { { 28.3f, 230.4f }, { 27.7f, 233.4f }, { 26, 236 }, { 23.4f, 237.7f }, { 20.4f, 238.3f }, { 17.4f, 237.7f }, { 14.8f, 236 }, { 13.1f, 233.4f }, { 12.5f, 230.4f }, { 13.1f, 227.4f }, { 14.8f, 224.8f }, { 17.4f, 223.1f }, { 20.4f, 222.5f }, { 23.4f, 223.1f }, { 26, 224.8f }, { 27.7f, 227.4f } };
static const float ko_gown_rose1[][2] = { { 60.8f, 230.4f }, { 60.2f, 233.4f }, { 58.5f, 236 }, { 55.9f, 237.7f }, { 52.9f, 238.3f }, { 49.9f, 237.7f }, { 47.3f, 236 }, { 45.6f, 233.4f }, { 45, 230.4f }, { 45.6f, 227.4f }, { 47.3f, 224.8f }, { 49.9f, 223.1f }, { 52.9f, 222.5f }, { 55.9f, 223.1f }, { 58.5f, 224.8f }, { 60.2f, 227.4f } };
static const float ko_gown_rose2[][2] = { { 92.8f, 230.4f }, { 92.2f, 233.4f }, { 90.5f, 236 }, { 87.9f, 237.7f }, { 84.9f, 238.3f }, { 81.9f, 237.7f }, { 79.3f, 236 }, { 77.6f, 233.4f }, { 77, 230.4f }, { 77.6f, 227.4f }, { 79.3f, 224.8f }, { 81.9f, 223.1f }, { 84.9f, 222.5f }, { 87.9f, 223.1f }, { 90.5f, 224.8f }, { 92.2f, 227.4f } };
static const float ko_gown_over[][2] = { { 88.9f, 128 }, { 88.9f, 135.4f }, { 87.5f, 148.3f }, { 87, 156.9f }, { 88.6f, 160.4f }, { 87.7f, 169.7f }, { 87.9f, 175.4f }, { 89.4f, 177.6f }, { 88.8f, 184 }, { 87.6f, 191.1f }, { 88, 194.7f }, { 89.4f, 196.9f }, { 88.7f, 205.4f }, { 90, 211.1f }, { 90, 219 }, { 91.4f, 221.9f }, { 96.1f, 225.8f }, { 99.3f, 231.9f }, { 102.1f, 237.6f }, { 105.7f, 241.9f }, { 110, 244.7f }, { 112.5f, 248.3f }, { 115, 251.9f }, { 120.7f, 254.7f }, { 200, 262 }, { 200, 128 } };
static const float ko_gown_upper[][2] = { { 94.1f, 128 }, { 94.3f, 136.1f }, { 97.1f, 151.9f }, { 100, 169.7f }, { 100.7f, 191.1f }, { 102.9f, 201.9f }, { 107.1f, 214 }, { 110.7f, 224.7f }, { 116.4f, 232.6f }, { 122.1f, 236.1f }, { 127.9f, 236.9f }, { 178.6f, 237.2f }, { 200, 237.2f }, { 200, 128 } };
static const float ko_gown_shoe[][2] = { { 129.7f, 41.7f }, { 137.2f, 49.6f }, { 140.4f, 53.9f }, { 145.4f, 58.5f }, { 151.1f, 61 }, { 157.6f, 61.4f }, { 164, 59.6f }, { 169.7f, 54.6f }, { 172.8f, 50.3f }, { 175.8f, 48.9f }, { 175.8f, 68.6f }, { 191.1f, 66.4f }, { 195.4f, 68.1f }, { 208.3f, 69 }, { 226.9f, 67.1f }, { 254.7f, 63.1f }, { 269, 61.1f }, { 269, 79.9f }, { 254.7f, 79.9f }, { 236.9f, 81 }, { 223.3f, 85.3f }, { 209, 91 }, { 200.4f, 94.6f }, { 191.1f, 96 }, { 129.7f, 96 } };
static const float ko_gown_sole[][2] = { { 129.7f, 96 }, { 191.1f, 96 }, { 200.4f, 94.6f }, { 209, 91 }, { 223.3f, 85.3f }, { 236.9f, 81 }, { 254.7f, 79.9f }, { 269, 79.9f }, { 269, 103.1f }, { 234.9f, 103.1f }, { 234.9f, 98.9f }, { 232.9f, 85.5f }, { 226.9f, 86 }, { 219.7f, 87.8f }, { 209.7f, 91.7f }, { 201.1f, 96 }, { 192, 98.9f }, { 192, 103.1f }, { 129.7f, 103.1f } };
static const float ko_gown_nail[][2] = { { 228.4f, 7.8f }, { 228.2f, 8.9f }, { 227.6f, 9.8f }, { 226.7f, 10.4f }, { 225.7f, 10.6f }, { 224.7f, 10.4f }, { 223.8f, 9.8f }, { 223.2f, 8.9f }, { 223, 7.8f }, { 223.2f, 6.7f }, { 223.8f, 5.8f }, { 224.7f, 5.2f }, { 225.7f, 5 }, { 226.7f, 5.2f }, { 227.6f, 5.8f }, { 228.2f, 6.7f } };
static KoLayer ko_gown_layer[] = {
    KO_L(0.0078f, 1.8f, ko_gown_collar_l, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0078f, 1.8f, ko_gown_collar_r, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0050f, 2.2f, ko_gown_placket, 0, 0, 1, -9, -8, 99, 104),
    KO_L(0.0060f, 2.6f, ko_gown_pendant, 2, 0, 0, -99, -98, 900, 901),
    KO_L(0.0034f, 1.3f, ko_gown_ball, 3, 0, 0, -99, -98, 900, 901),
    KO_L(0.0020f, 0.9f, ko_gown_chain_a, 3, 0, 0, -99, -98, 900, 901),
    KO_L(0.0020f, 0.9f, ko_gown_chain_b, 3, 0, 0, -99, -98, 900, 901),
    KO_L(0.0020f, 0.9f, ko_gown_chain_c, 3, 0, 0, -99, -98, 900, 901),
    KO_L(0.0050f, 1.3f, ko_gown_band, 0, 0, 1, 141, 150, 250, 254.6f),
    KO_L(0.0080f, 5.0f, ko_gown_rose0, 0, 0, 1, 141, 150, 250, 254.6f),
    KO_L(0.0080f, 5.0f, ko_gown_rose1, 0, 0, 1, 141, 150, 250, 254.6f),
    KO_L(0.0080f, 5.0f, ko_gown_rose2, 0, 0, 1, 141, 150, 250, 254.6f),
    KO_L(0.0150f, 2.6f, ko_gown_over, 0, 0, 1, 141, 150, 900, 901),
    KO_L(0.0240f, 2.6f, ko_gown_upper, 0, 0, 1, 141, 152, 300, 301),
    KO_L(0.0028f, 1.3f, ko_gown_shoe, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0042f, 1.0f, ko_gown_sole, 7, 0, 0, -99, -98, 900, 901),
    KO_L(0.0012f, 1.0f, ko_gown_nail, 2, 0, 0, -99, -98, 900, 901),
};
static const float ko_maid_bib[][2] = { { 110.6f, 23.6f }, { 111.7f, 22.6f }, { 113.1f, 23.2f }, { 114.6f, 30.7f }, { 115.9f, 37.9f }, { 115.6f, 43.6f }, { 117.4f, 47.5f }, { 121.7f, 48.9f }, { 136, 51.1f }, { 148.1f, 51.8f }, { 160.3f, 50.9f }, { 173.1f, 49.1f }, { 176.7f, 46.4f }, { 177.3f, 42.9f }, { 177.3f, 34.3f }, { 178.9f, 26.1f }, { 181.4f, 26.1f }, { 181.3f, 35.7f }, { 181.7f, 45.7f }, { 182.4f, 49.3f }, { 182.1f, 59.3f }, { 180.6f, 69.3f }, { 177.4f, 80 }, { 173.4f, 95 }, { 173.4f, 100 }, { 119.6f, 100 }, { 119.6f, 95 }, { 116, 82.9f }, { 113.1f, 72.9f }, { 111.4f, 60.7f }, { 110.6f, 48.6f }, { 111.4f, 40 }, { 111, 28.6f } };
static const float ko_maid_yoke[][2] = { { 218.7f, 25.1f }, { 221, 25.1f }, { 223.9f, 31.4f }, { 227.1f, 41.4f }, { 229.6f, 57.1f }, { 231.7f, 63.6f }, { 236.7f, 67.5f }, { 256, 68.2f }, { 270.3f, 68.2f }, { 270.3f, 100 }, { 224.9f, 100 }, { 224.9f, 95 }, { 225.6f, 64.3f }, { 225.3f, 55 }, { 223.1f, 42.9f }, { 220.3f, 31.4f } };
static const float ko_maid_collar[][2] = { { 157.4f, 15.9f }, { 184.9f, 15.9f }, { 191.9f, 24.3f }, { 197.8f, 15.9f }, { 270.3f, 15.9f }, { 270.3f, 25.5f }, { 157.4f, 25.5f } };
static const float ko_maid_band[][2] = { { 157.4f, 23.2f }, { 175.3f, 23.9f }, { 191.7f, 24.6f }, { 216.7f, 22.7f }, { 256, 23 }, { 270.3f, 23 }, { 270.3f, 26.1f }, { 233.1f, 25.9f }, { 216.7f, 24.7f }, { 191.7f, 26.4f }, { 175.3f, 25.4f }, { 157.4f, 25.3f } };
static const float ko_maid_sash[][2] = { { 80, 95.6f }, { 270, 95.6f }, { 270, 121.7f }, { 80, 121.7f } };
static const float ko_maid_cuff[][2] = { { 38, 57 }, { 97, 57 }, { 97, 65.2f }, { 38, 65.2f } };
static const float ko_maid_sock[][2] = { { 207, 190 }, { 270, 190 }, { 270, 270 }, { 207, 270 } };
static const float ko_maid_sockcuff[][2] = { { 207, 190 }, { 213.3f, 190 }, { 213.3f, 270 }, { 207, 270 } };
static const float ko_maid_shoe[][2] = { { 42.1f, 210.2f }, { 35.7f, 211.6f }, { 30, 215.6f }, { 26.8f, 220.6f }, { 25.9f, 225.6f }, { 27.5f, 231.3f }, { 31.4f, 236.3f }, { 37.1f, 239.5f }, { 42.1f, 240.7f }, { 50, 237 }, { 53.6f, 235.2f }, { 77.1f, 235.2f }, { 80.7f, 234.1f }, { 82.1f, 232 }, { 82.1f, 219.1f }, { 81.1f, 216.6f }, { 77.1f, 214.9f }, { 53.6f, 214.9f }, { 50, 213.4f } };
static const float ko_maid_strap[][2] = { { 44.3f, 208.6f }, { 48.2f, 208.6f }, { 49.4f, 209.9f }, { 49.4f, 243.8f }, { 48.2f, 245.2f }, { 44.3f, 245.2f }, { 43, 243.8f }, { 43, 209.9f } };
static const float ko_maid_buckle[][2] = { { 48.1f, 242.1f }, { 47.8f, 243.3f }, { 46.9f, 244.2f }, { 45.7f, 244.5f }, { 44.5f, 244.2f }, { 43.6f, 243.3f }, { 43.3f, 242.1f }, { 43.6f, 240.9f }, { 44.5f, 240 }, { 45.7f, 239.7f }, { 46.9f, 240 }, { 47.8f, 240.9f } };
static const float ko_maid_hem[][2] = { { 96.9f, 186.1f }, { 101.9f, 185.4f }, { 104.7f, 184.4f }, { 111.9f, 185.2f }, { 118.6f, 184.4f }, { 121.9f, 185.4f }, { 126.9f, 186.2f }, { 138.3f, 186.4f }, { 142.2f, 188.9f }, { 150.4f, 190.7f }, { 155.4f, 190.7f }, { 158.3f, 193.1f }, { 164, 194.8f }, { 172.6f, 194.6f }, { 177.6f, 193.1f }, { 182.6f, 195.2f }, { 192.9f, 195.2f }, { 196, 193 }, { 201.1f, 194.8f }, { 206.9f, 194.6f }, { 222.6f, 194.6f }, { 222.6f, 205.6f }, { 163.3f, 205.6f }, { 138.3f, 197.1f }, { 79.7f, 196.1f }, { 79.7f, 186.1f } };
static const float ko_maid_cord_l[][2] = { { 122.6f, 25.4f }, { 132.9f, 28.7f }, { 144.4f, 32.1f }, { 144.8f, 30.7f }, { 133.4f, 27.3f }, { 123, 23.9f } };
static const float ko_maid_cord_r[][2] = { { 149.8f, 32.2f }, { 160.5f, 29.3f }, { 170.6f, 25.3f }, { 170, 23.9f }, { 160.1f, 27.9f }, { 149.4f, 30.7f } };
static const float ko_maid_loop_l[][2] = { { 144, 31.5f }, { 135.6f, 33.7f }, { 129.6f, 39.1f }, { 131.2f, 44.4f }, { 135.3f, 46.4f }, { 139.5f, 44.6f }, { 143.9f, 36.1f }, { 142.4f, 35.4f }, { 138.2f, 43.6f }, { 135.3f, 44.8f }, { 132.5f, 43.4f }, { 131, 39.7f }, { 136.4f, 35.1f }, { 144.4f, 33.1f } };
static const float ko_maid_loop_r[][2] = { { 149.6f, 33.1f }, { 157, 35.1f }, { 162, 39.7f }, { 160.5f, 43.4f }, { 157.8f, 44.8f }, { 154.9f, 43.7f }, { 151, 35.4f }, { 149.6f, 36.1f }, { 153.6f, 44.6f }, { 157.8f, 46.4f }, { 161.8f, 44.4f }, { 163.5f, 39.1f }, { 157.8f, 33.7f }, { 150, 31.5f } };
static const float ko_maid_tail_l[][2] = { { 140.5f, 39.9f }, { 139, 48.5f }, { 138, 55.6f }, { 139.3f, 55.8f }, { 140.4f, 48.7f }, { 141.8f, 40.1f } };
static const float ko_maid_tail_r[][2] = { { 150.9f, 40.1f }, { 152.5f, 48.7f }, { 153.7f, 55.8f }, { 155, 55.6f }, { 153.8f, 48.4f }, { 152.3f, 39.9f } };
static const float ko_maid_knot[][2] = { { 144.2f, 30.4f }, { 145.3f, 29.9f }, { 148.5f, 29.9f }, { 149.6f, 30.4f }, { 149.4f, 33.6f }, { 148.1f, 35.4f }, { 145.9f, 35.4f }, { 144.4f, 33.6f } };
static const float ko_maid_nail0[][2] = { { 107.2f, 203.9f }, { 107.1f, 204.5f }, { 106.6f, 205 }, { 106, 205.2f }, { 105.4f, 205 }, { 104.9f, 204.5f }, { 104.8f, 203.9f }, { 104.9f, 203.3f }, { 105.4f, 202.8f }, { 106, 202.7f }, { 106.6f, 202.8f }, { 107.1f, 203.3f } };
static const float ko_maid_nail1[][2] = { { 113.2f, 202.9f }, { 113.1f, 203.5f }, { 112.6f, 204 }, { 112, 204.2f }, { 111.4f, 204 }, { 110.9f, 203.5f }, { 110.8f, 202.9f }, { 110.9f, 202.3f }, { 111.4f, 201.8f }, { 112, 201.7f }, { 112.6f, 201.8f }, { 113.1f, 202.3f } };
static const float ko_maid_nail2[][2] = { { 120.8f, 200.9f }, { 120.6f, 201.5f }, { 120.1f, 202 }, { 119.5f, 202.2f }, { 118.9f, 202 }, { 118.4f, 201.5f }, { 118.2f, 200.9f }, { 118.4f, 200.3f }, { 118.9f, 199.8f }, { 119.5f, 199.7f }, { 120.1f, 199.8f }, { 120.6f, 200.3f } };
static const float ko_maid_nail3[][2] = { { 128.2f, 202.9f }, { 128, 203.5f }, { 127.5f, 204 }, { 126.9f, 204.2f }, { 126.3f, 204 }, { 125.8f, 203.5f }, { 125.7f, 202.9f }, { 125.8f, 202.3f }, { 126.3f, 201.8f }, { 126.9f, 201.7f }, { 127.5f, 201.8f }, { 128, 202.3f } };
static KoLayer ko_maid_layer[] = {
    KO_L(0.0095f, 2.0f, ko_maid_bib, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0095f, 2.0f, ko_maid_yoke, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0050f, 1.5f, ko_maid_collar, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0046f, 0.9f, ko_maid_band, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0130f, 2.6f, ko_maid_sash, 0, 0, 5, -99, -98, 900, 901),
    KO_L(0.0055f, 1.8f, ko_maid_cuff, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0020f, 1.2f, ko_maid_sock, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0055f, 1.8f, ko_maid_sockcuff, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0030f, 1.2f, ko_maid_shoe, 7, 1, 0, -99, -98, 900, 901),
    KO_L(0.0052f, 1.4f, ko_maid_strap, 7, 0, 0, -99, -98, 900, 901),
    KO_L(0.0085f, 1.5f, ko_maid_buckle, 3, 0, 0, -99, -98, 900, 901),
    KO_L(0.0065f, 1.5f, ko_maid_hem, 0, 0, 6, -99, -98, 900, 901),
    KO_L(0.0042f, 0.7f, ko_maid_cord_l, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0042f, 0.7f, ko_maid_cord_r, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0044f, 0.7f, ko_maid_loop_l, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0044f, 0.7f, ko_maid_loop_r, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0052f, 0.6f, ko_maid_tail_l, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0052f, 0.6f, ko_maid_tail_r, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0060f, 1.4f, ko_maid_knot, 0, 0, 0, -99, -98, 900, 901),
    KO_L(0.0012f, 0.8f, ko_maid_nail0, 2, 0, 0, -99, -98, 900, 901),
    KO_L(0.0012f, 0.8f, ko_maid_nail1, 2, 0, 0, -99, -98, 900, 901),
    KO_L(0.0012f, 0.8f, ko_maid_nail2, 2, 0, 0, -99, -98, 900, 901),
    KO_L(0.0012f, 0.8f, ko_maid_nail3, 2, 0, 0, -99, -98, 900, 901),
};

enum { KO_FOLD = 1, KO_PUFF, KO_TUBE, KO_DOME, KO_SKIRT };  // KO_SKIRT: deep folds that run from the waist to the hem, where they are painted (ko_skirt)
#define KO_FOLDS(z) ((z)->kind == KO_FOLD || (z)->kind == KO_SKIRT)
typedef struct { float u0, v0, u1, v1; int kind, k; float amp, gain; int open; float wave, wx, wy, w0, w1, per, ph, lift; } KoZone;  // k: how fine, amp: metres, gain: how strong the picture counts (KO_PUFF: how far the belly reaches in), open: its inside is seen; wave: a frill, the whole card swings to and fro by this many metres, from the line w0 (still) to w1 along wx, wy; per: length of a wave across, ph: where one is highest (per 0: where the picture is bright, ph: size of its folds); lift: it stands away from what lies below
static const KoZone ko_gown_zone[] = { { 0, 137, 181, 257, KO_SKIRT, 6, 0.0310f, 1.2f, 1 }, { 0, 36, 133, 103, KO_FOLD, 4, 0.0055f, 5.0f, 0 }, { 164, 100, 225, 148, KO_FOLD, 4, 0.0095f, 5.0f, 0 },
    { 54, 105, 90, 151, KO_PUFF, 5, 0.0024f, 5, 1, 0.0080f, -1, 0, -79, -58, 16, -127, 0 }, { 176, 151, 209, 214, KO_PUFF, 5, 0.0024f, 5, 1, 0.0080f, 1, 0, 185, 204, 14.7f, 174, 0 }, { 209, 111, 257, 175, KO_PUFF, 5, 0.0024f, 5, 1, 0.0080f, 0.93f, 0.36f, 259, 277, 16.5f, 23.2f, 0 }, { 209, 175, 257, 257, KO_PUFF, 6, 0.0225f, 11, 1, 0.0065f, 0, 1, 196, 215, 0, 4, 0.015f }, { 136, 44, 257, 81, KO_FOLD, 4, 0.0036f, 4.0f, 0 } };
static const KoZone ko_maid_zone[] = { { 22, 88, 95, 195, KO_PUFF, 6, 0.0240f, 13, 1, 0.0060f, 0, 1, 146, 170, 0, 4, 0.012f }, { 0, 0, 48.6f, 131, KO_PUFF, 6, 0.0022f, 8, 1, 0.0110f, 1, 0, 1, 20, 0, 6, 0.003f }, { 48.7f, 0, 88, 57, KO_FOLD, 4, 0.0090f, 16, 0 }, { 88, 25, 257, 95.5f, KO_FOLD, 4, 0.0052f, 4.5f, 0 },
    { 95, 95.5f, 257, 122.6f, KO_FOLD, 4, 0.0060f, 6, 0 }, { 96, 122.6f, 207.5f, 206, KO_SKIRT, 6, 0.0320f, 1.5f, 1 }, { 207.5f, 122.6f, 257, 206, KO_PUFF, 6, 0.0150f, 11, 1, 0.0070f, 0, 1, 123, 134, 0, 3, 0.027f } };
static const KoZone ko_blond_zone[] = { { 72, 14, 129, 76, KO_FOLD, 5, 0.0080f, 5.0f, 0 }, { 67, 52, 129, 103, KO_FOLD, 5, 0.0070f, 5.0f, 0 }, { 50, 0, 128, 13, KO_TUBE, 4, 0.0075f, 0, 0 }, { 73, 98, 110, 128, KO_PUFF, 6, 0.0200f, 10, 1 } };
static const KoZone ko_rose_zone[] = { { 48, 42, 126, 128, KO_DOME, 7, 0.0040f, 1.0f, 1 }, { 2, 53, 45, 125, KO_PUFF, 5, 0.0060f, 9, 1 } };
static const KoZone ko_lace_zone[] = { { -1, -1, 129, 129, KO_PUFF, 6, 0.0040f, 6, 1, 0.0120f, 0, -1, -98, -56, 0, 12, 0 } };

#define KO_UV 512
typedef struct { uint64_t id; int size, nz, nl; const KoZone *z; KoLayer *l; float *h, *raw, *w; int16_t (*uv)[6]; int nuv, calm, ncut; int16_t cut[256][4]; } KoTex;  // cut: where two different places of the picture meet on her
enum { KO_GOWN, KO_MAID, KO_BLOND, KO_ROSE, KO_LACE, KO_N };
static KoTex ko_tex[KO_N] = {
    { 0x0fc8f7403f9ccb23ull, 256, sizeof(ko_gown_zone) / sizeof(KoZone), sizeof(ko_gown_layer) / sizeof(KoLayer), ko_gown_zone, ko_gown_layer, 0, 0, 0, 0, 0 },
    { 0x533e93c72589ff3full, 256, sizeof(ko_maid_zone) / sizeof(KoZone), sizeof(ko_maid_layer) / sizeof(KoLayer), ko_maid_zone, ko_maid_layer, 0, 0, 0, 0, 0 },
    { 0x2553b4f273d25a41ull, 128, sizeof(ko_blond_zone) / sizeof(KoZone), 0, ko_blond_zone, 0, 0, 0, 0, 0, 0 },
    { 0xc2b92e1112cd0f1eull, 128, sizeof(ko_rose_zone) / sizeof(KoZone), 0, ko_rose_zone, 0, 0, 0, 0, 0, 0 },
    { 0x02e451c1aa2644b2ull, 128, sizeof(ko_lace_zone) / sizeof(KoZone), 0, ko_lace_zone, 0, 0, 0, 0, 0, 0 } };

static int am_near(const float *a, const float *b);
static int ko_zone(const KoTex *x, float u, float v) {  // number + 1
    for (int i = 0; i < x->nz; i++) { const KoZone *z = &x->z[i]; if (u >= z->u0 && u < z->u1 && v >= z->v0 && v < z->v1 && !(x == &ko_tex[KO_MAID] && !i && u / 48 + v / 130 < 1) && !(x == &ko_tex[KO_MAID] && i == 5 && u < 131 && v > 196)) return i + 1; }  // that corner is her fingers
    return 0;
}
static void ko_blur(float *a, int n, int r) {  // a box, both ways
    static float t[256];
    for (int way = 0; way < 2; way++) for (int y = 0; y < n; y++) {
        int step = way ? n : 1, at = way ? y : y * n;
        for (int x = 0; x < n; x++) t[x] = a[at + x * step];
        for (int x = 0; x < n; x++) {
            float s = 0;
            for (int i = -r; i <= r; i++) { int q = x + i; s += t[q < 0 ? 0 : q > n - 1 ? n - 1 : q]; }
            a[at + x * step] = s / (2 * r + 1);
        }
    }
}
static float am_inside(const AmLayer *l, float u, float v);
// The folds of a skirt. Across every piece of the picture the brightness is read along the way the cloth falls, so that
// one painted fold becomes one deep, even fold from the waist to the hem. Rows: v, left and right border of the piece.
typedef struct { int n; float at[5][3]; } KoPanel;
static const KoPanel ko_gown_panel[] = { { 5, { { 138, 26, 46 }, { 160, 16, 57 }, { 191, 9, 63 }, { 203, 7, 65 }, { 254, 1, 72 } } }, { 5, { { 138, 90, 105 }, { 161, 82, 114 }, { 193, 77, 119 }, { 203, 76, 120 }, { 254, 73, 123 } } },
    { 5, { { 138, 141, 157 }, { 159, 131.5f, 167 }, { 168, 128, 170 }, { 190, 126.5f, 174 }, { 254, 124, 177 } } } };
static const KoPanel ko_maid_panel[] = { { 2, { { 122, 99.5f, 201 }, { 205, 99.5f, 207 } } } };
static int ko_cloth_at(int maid, float u, float v) {  // which cloth is seen there: 0 the light one, 1 the one over it, 2 its frill, 3 the lace, 4 the hem of the light one
    if (maid) return v > (u < 126 ? 185 : u < 160 ? 185 + (u - 126) * 0.27f : 194) ? 2 : 0;
    if (am_inside(&ko_gown_layer[12].l, u, v) > 0) return v > 237 ? 2 : 1;
    return v > 244 ? 4 : v > 219 ? 3 : 0;
}
// The gown: gathers that run without a break from the waist to the hem. Where they lie comes from the painted ones: n folds
// side by side, each moved to the brightest line near it, the valley to the darkest between two. At both borders of the piece
// the height is 0, so the pieces meet. f: brightness by row and place across.
static void ko_gathers(float (*f)[128], int n, float *h) {
    enum { A = 128 };
    static const float high[6] = { 1.0f, 0.78f, 1.06f, 0.72f, 0.96f, 0.84f };
    float m[A] = { 0 }, s[A], top[6], low[6];
    for (int v = 150; v < 215; v++) for (int a = 0; a < A; a++) m[a] += f[v][a] / 65;
    for (int a = 0; a < A; a++) {
        float t = 0, w = 0;
        for (int d = -6; d <= 6; d++) if (a + d >= 0 && a + d < A) { float k = expf(-d * d / 9.f); t += m[a + d] * k; w += k; }
        s[a] = t / w;
    }
    float step = (float)A / n;
    for (int i = 0; i < n; i++) {
        int at = (int)((i + 0.25f) * step), r = (int)(0.17f * step), best = at;
        for (int a = at - r; a <= at + r; a++) if (a > 1 && s[a] > s[best]) best = a;
        top[i] = (float)best;
    }
    for (int i = 0; i < n; i++) {
        float b = i < n - 1 ? top[i + 1] : A + 0.25f * step;
        int at = (int)(0.5f * (top[i] + b)), r = (int)(0.15f * step), best = at;
        for (int a = at - r; a <= at + r; a++) if (a < A - 2 && s[a] < s[best]) best = a;
        low[i] = (float)best;
    }
    for (int a = 0; a < A; a++) {
        if (a <= top[0]) { h[a] = high[0] * sinf(1.5708f * (a + 0.5f) / (top[0] + 0.5f)); continue; }
        if (a >= low[n - 1]) { h[a] = -cosf(1.5708f * (a - low[n - 1]) / (A - low[n - 1])); continue; }
        int i = 0;
        while (i < n - 1 && a >= top[i + 1]) i++;
        float t = a < low[i] ? (a - top[i]) / (low[i] - top[i]) : (top[i + 1] - a) / (top[i + 1] - low[i]), hi = high[a < low[i] ? i : i + 1];
        h[a] = -1 + (hi + 1) * (1 - powf(t, 1.75f));  // round above, narrow below
    }
}
static float ko_gloss[256 * 256];  // the painted gloss on the gown's folds steps back a little: there the real light runs over real ones
static void ko_skirt(KoTex *x, const float *lum) {
    int maid = x == &ko_tex[KO_MAID], np = maid ? 1 : 3, zone = maid ? 5 : 0;
    if (x != &ko_tex[KO_GOWN] && !maid) return;
    enum { A = 128, V = 256 };
    static float M[V][A], f[V][A], g[V][A];
    static uint8_t C[V][A];
    for (int p = 0; p < np; p++) {
        const KoPanel *P = maid ? &ko_maid_panel[p] : &ko_gown_panel[p];
        static float lo[V], hi[V];
        for (int v = 0; v < V; v++) {
            int k = 0;
            while (k < P->n - 2 && v + 0.5f > P->at[k + 1][0]) k++;
            float t = (v + 0.5f - P->at[k][0]) / (P->at[k + 1][0] - P->at[k][0]);
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            lo[v] = P->at[k][1] + (P->at[k + 1][1] - P->at[k][1]) * t; hi[v] = P->at[k][2] + (P->at[k + 1][2] - P->at[k][2]) * t;
            for (int a = 0; a < A; a++) {
                float u = lo[v] + (hi[v] - lo[v]) * (a + 0.5f) / A - 0.5f;
                int i = (int)(u < 0 ? 0 : u);
                float r = u - i;
                M[v][a] = lum[v * V + i] * (1 - r) + lum[v * V + (i < V - 1 ? i + 1 : i)] * r;
                C[v][a] = (uint8_t)ko_cloth_at(maid, u + 0.5f, v + 0.5f);
            }
        }
        int top = maid ? 125 : 141;
        for (int v = top; v < V; v++) for (int a = 0; a < A; a++) {  // along the cloth
            int c = C[v][a] == 3 ? 0 : C[v][a], R = c == 2 || c == 4 ? 5 : 14, at = C[v][a] == 3 ? 214 : v;
            float s = 0, w = 0;
            for (int d = -R; d <= R; d++) { int q = at + d; if (q < top || q > 254 || C[q][a] != c) continue; float k = 1 - fabsf((float)d) / (R + 1); s += M[q][a] * k; w += k; }
            f[v][a] = w > 0 ? s / w : M[v][a];
        }
        for (int v = top; v < V; v++) {
            for (int a = 0; a < A; a++) {  // against its neighbours
                int c = C[v][a] == 3 ? 0 : C[v][a], W = maid ? c == 2 ? 9 : 22 : c == 2 || c == 4 ? 13 : 24;
                float s = 0, w = 0, s1 = 0, w1 = 0;
                for (int d = -W; d <= W; d++) { int q = a + d; if (q < 0 || q >= A || (C[v][q] == 3 ? 0 : C[v][q]) != c) continue; float k = expf(-4.f * d * d / (W * W)), k1 = expf(-d * d / (c == 2 || c == 4 ? maid ? 3.f : 7.f : 22.f)); s += f[v][q] * k; w += k; s1 += f[v][q] * k1; w1 += k1; }
                g[v][a] = s1 / w1 - s / w;
            }
            float all[5] = { 0 }, num[5] = { 0 };
            for (int a = 0; a < A; a++) { all[C[v][a]] += g[v][a] * g[v][a]; num[C[v][a]]++; }
            for (int a = 0; a < A; a++) { int c = C[v][a]; g[v][a] = tanhf(x->z[zone].gain * g[v][a] / (sqrtf(all[c] / num[c]) + 0.004f)); }
        }
        float big[A] = { 0 };
        if (!maid) ko_gathers(f, p ? 4 : 5, big);
        for (int v = top; v < V; v++) for (int u = 0; u < V; u++) {
            if (ko_zone(x, u + 0.5f, v + 0.5f) != zone + 1) continue;
            float a = (u + 0.5f - lo[v]) / (hi[v] - lo[v]);
            if (a < -0.06f || a > 1.06f) continue;
            a = (a < 0 ? 0 : a > 1 ? 1 : a) * A - 0.5f;
            int i = (int)(a < 0 ? 0 : a), c = ko_cloth_at(maid, u + 0.5f, v + 0.5f);
            float r = a < 0 ? 0 : a - i, down = am_ease(maid ? 124.f : 140.f, maid ? 190.f : 235.f, (float)v);
            x->raw[v * V + u] = (g[v][i] * (1 - r) + g[v][i < A - 1 ? i + 1 : i] * r) * (0.30f + 0.70f * down) * (c == 2 ? maid ? 0.62f : 0.75f : c == 4 ? 0.8f : 1);
            if (!maid) {
                float mean = 0, num = 0, own = f[v][i];
                for (int q = 0; q < A; q++) if (C[v][q] == c) { mean += f[v][q]; num++; }
                if (c < 2 && num > 0 && own > 0.01f) { float k = 0.94f * powf(mean / num / own, 0.65f); ko_gloss[v * V + u] = k < 0.62f ? 0.62f : k > 1 ? 1 : k; }
                float b = big[i] * (1 - r) + big[i < A - 1 ? i + 1 : i] * r;
                x->raw[v * V + u] = b * (0.26f + 0.74f * am_ease(136, 200, (float)v)) + x->raw[v * V + u] * (c == 2 || c == 4 ? 0.34f : 0.12f);  // the frill at the hem goes with them
            }
        }
    }
    static float t[V * V];
    memcpy(t, x->raw, sizeof(t));
    ko_blur(t, V, 1);
    const KoZone *z = &x->z[zone];
    for (int v = (int)z->v0; v < V && v < z->v1; v++) for (int u = (int)z->u0; u < V && u < z->u1; u++) x->raw[v * V + u] = t[v * V + u];
}
static void ko_waves(KoTex *x, const uint32_t *px) {  // how the cards swing, metres
    int n = x->size;
    static float L[256 * 256];
    for (int i = 0; i < n * n; i++) { uint32_t c = px[i]; L[i] = ((c & 255) + (c >> 8 & 255) * 2 + (c >> 16 & 255)) / 1020.f; }
    for (int v = 0; v < n; v++) for (int u = 0; u < n; u++) {
        float U = u + 0.5f, V = v + 0.5f, h = 0;
        int k = ko_zone(x, U, V);
        const KoZone *z = k ? &x->z[k - 1] : NULL;
        x->w[v * n + u] = 0;
        if (!z || (z->wave == 0 && z->lift == 0)) continue;
        float at = (U * z->wx + V * z->wy - z->w0) / (z->w1 - z->w0);
        at = at < 0 ? 0 : at > 1 ? 1 : at * at * (3 - 2 * at);
        if (z->per > 0) h = cosf(6.2831853f * (-U * z->wy + V * z->wx - z->ph) / z->per);
        else {
            float s = 0, w = 0, s1 = 0, w1 = 0;
            int R = (int)z->ph;
            for (int b = -R; b <= R; b++) for (int a = -R; a <= R; a++) {
                int X = u + a, Y = v + b;
                if (X < 0 || Y < 0 || X >= n || Y >= n || px[Y * n + X] >> 24 < 128) continue;
                float d = (float)(a * a + b * b), k0 = expf(-2.f * d / (R * R)), k1 = expf(-d / (R * R * 0.08f + 0.5f));
                s += L[Y * n + X] * k0; w += k0; s1 += L[Y * n + X] * k1; w1 += k1;
            }
            if (w > 0 && w1 > 0) h = tanhf((s1 / w1 - s / w) * 16);
        }
        x->w[v * n + u] = at * (z->wave * h + z->lift);
    }
    for (int i = 0; i < 2; i++) ko_blur(x->w, n, 1);
}
static float ko_wave(const KoTex *x, float u, float v) {
    int n = x->size;
    float a = u - 0.5f, b = v - 0.5f;
    a = a < 0 ? 0 : a > n - 1.001f ? n - 1.001f : a; b = b < 0 ? 0 : b > n - 1.001f ? n - 1.001f : b;
    int i = (int)a, j = (int)b;
    a -= i; b -= j;
    const float *p = &x->w[j * n + i];
    return (p[0] * (1 - a) + p[1] * a) * (1 - b) + (p[n] * (1 - a) + p[n + 1] * a) * b;
}
// The apron hangs in front of the skirt: how far a place of the picture lies outside its outline (inside: negative).
static float ko_apron[256 * 256];
static void ko_apron_learn(const float *in) {
    enum { R = 12 };
    for (int v = 100; v < 220; v++) for (int u = 190; u < 256; u++) {
        int me = u >= 208 && v >= 123 && v < 206 && in[v * 256 + u] > 0;
        float best = R;
        for (int b = -R; b <= R; b++) for (int a = -R; a <= R; a++) {
            int U = u + a, V = v + b, it = U >= 208 && U < 256 && V >= 123 && V < 206 && in[V * 256 + U] > 0;
            if (it != me) best = fminf(best, sqrtf((float)(a * a + b * b)));
        }
        ko_apron[v * 256 + u] = me ? -best : best;
    }
}
static const RbT *ko_card[24];
static int ko_cards;
static float ko_under(const float *p) {  // 1: right below it, 0: free
    float best = 1e9f, su = 0, sv = 0;
    for (int i = 0; i < ko_cards; i++) {
        const RbT *t = ko_card[i];
        float e[3], f[3], q[3], g[3];
        for (int k = 0; k < 3; k++) { e[k] = t->v[1].wp[k] - t->v[0].wp[k]; f[k] = t->v[2].wp[k] - t->v[0].wp[k]; q[k] = p[k] - t->v[0].wp[k]; }
        float ee = dot3(e, e), ef = dot3(e, f), ff = dot3(f, f), det = ee * ff - ef * ef, qe = dot3(q, e), qf = dot3(q, f);
        if (det < 1e-18f) continue;
        float a = (ff * qe - ef * qf) / det, b = (ee * qf - ef * qe) / det, out = fmaxf(fmaxf(-a, -b), a + b - 1);
        for (int k = 0; k < 3; k++) g[k] = q[k] - a * e[k] - b * f[k];
        if (dot3(g, g) > 0.07f * 0.07f || out > 0.6f || out >= best) continue;
        best = out < 0 ? 0 : out;
        su = (t->v[0].u * (1 - a - b) + t->v[1].u * a + t->v[2].u * b) * 256; sv = (t->v[0].v * (1 - a - b) + t->v[1].v * a + t->v[2].v * b) * 256;
    }
    if (best > 1) return 0;
    float cu = su < 190 ? 190 : su > 255 ? 255 : su, cv = sv < 100 ? 100 : sv > 219 ? 219 : sv;
    float d = ko_apron[(int)cv * 256 + (int)cu] + fabsf(su - cu) + fabsf(sv - cv);
    return 1 - am_ease(-1, 7.5f, d);
}
static void ko_learn(KoTex *x) {  // how high every place lies, between -1 and 1; the picture is in g_ds
    int n = x->size;
    float *lum = malloc(sizeof(float) * n * n * 3), *far_ = lum + n * n, *in = far_ + n * n;
    if (x == &ko_tex[KO_GOWN]) for (int i = 0; i < 256 * 256; i++) ko_gloss[i] = 1;
    x->raw = malloc(sizeof(float) * n * n * 3); x->h = x->raw + n * n; x->w = x->h + n * n;
    const uint32_t *px = rm_texels(&g_ds, n, n);
    for (int i = 0; i < n * n; i++) { uint32_t c = px[i]; lum[i] = ((c & 255) + (c >> 8 & 255) * 2 + (c >> 16 & 255)) / 1020.f; in[i] = c >> 24 > 127; }
    ko_blur(lum, n, 1);
    memcpy(far_, lum, sizeof(float) * n * n);
    for (int i = 0; i < 2; i++) ko_blur(far_, n, n == 256 ? 5 : 3);
    for (int v = 0; v < n; v++) for (int u = 0; u < n; u++) {
        int i = v * n + u, k = ko_zone(x, u + 0.5f, v + 0.5f);
        const KoZone *z = k ? &x->z[k - 1] : NULL;
        float h = 0;
        if (z && z->kind == KO_FOLD) h = tanhf((lum[i] - far_[i]) * z->gain);
        if (z && z->kind == KO_DOME) { float r = hypotf(u + 0.5f - 87, v + 0.5f - 85) / 41; h = r < 1 ? (0.75f * sqrtf(1 - r * r) + 0.45f * tanhf((lum[i] - far_[i]) * z->gain)) * (1 - am_ease(0.86f, 1, r)) : 0; }
        if (z && z->kind == KO_TUBE) { float t = (v + 0.5f - 6.5f) / 4.6f; h = t * t < 1 ? sqrtf(1 - t * t) : 0; }
        if (z && z->kind == KO_PUFF && in[i] > 0) {
            float R_ = z->gain, d = R_;
            int r = (int)R_ + 1;
            for (int b = -r; b <= r; b++) for (int a = -r; a <= r; a++) { int U = u + a, V = v + b; float e = sqrtf((float)(a * a + b * b)); if (e < d && U >= 0 && V >= 0 && U < n && V < n && !(in[V * n + U] > 0)) d = e; }
            float s = 1 - d / R_, rim = d < 1.3f ? 0 : d > 4 ? 1 : sqrtf((d - 1.3f) / 2.7f);
            h = rim * (0.62f * sqrtf(1 - s * s) + 0.38f * tanhf((lum[i] - far_[i]) * 6));
            if (h < 0) h = 0;
        }
        x->raw[i] = h;
    }
    ko_blur(x->raw, n, 1);
    if (x == &ko_tex[KO_MAID]) ko_apron_learn(in);
    if (x == &ko_tex[KO_LACE]) for (int v = 97; v < n; v++) for (int u = 0; u < n; u++) { float t = (v + 0.5f - 113) / 15; x->raw[v * n + u] = t * t < 1 ? 1.9f * sqrtf(sqrtf(1 - t * t)) : 0; }  // the band her cap sits on: a firm, stuffed hoop
    if (x == &ko_tex[KO_GOWN]) for (int v = 37; v < 103; v++) for (int u = 0; u < 133; u++) {
        float U = u + 0.5f, V = v + 0.5f, a = am_inside(&x->l[0].l, U, V), b = am_inside(&x->l[1].l, U, V), *r = &x->raw[v * n + u];
        if (a > 0 || b > 0) {  // the lace falls in waves, one for each of its painted bows; along the neckline it lies still
            float out = a > 0 ? am_ease(1, 9, V - (U < 14 ? 49 : U < 35 ? 49 - (U - 14) * 0.62f : 36)) : am_ease(1, 9, V - (U < 108 ? 38 : 42));
            *r = *r * 0.35f + 0.95f * out * cosf(6.2831853f * (a > 0 ? (U - 8.7f) / 16.4f : (U - 104.4f) / 18.4f));
        } else if (U > 60 && U < 81 && V > 50) {  // the seam at her back: a groove between two stitched edges
            float d = fabsf(U - 70.3f);
            *r += (0.45f * expf(-(d - 2.6f) * (d - 2.6f) / 1.6f) - 0.75f * expf(-d * d / 0.9f)) * am_ease(50, 55, V);
        }
        if (a <= 0 && b <= 0 && U > 45 && V > 96) *r += 0.5f * expf(-(V - 99) * (V - 99) / 2.f) - 0.5f * expf(-(V - 101.6f) * (V - 101.6f) / 0.9f);  // and the one at the waist
    }
    ko_skirt(x, lum);
    ko_waves(x, px);
    memcpy(x->h, x->raw, sizeof(float) * n * n);
    free(lum);
}
// Where two pieces of the picture meet on her, folds of one side know nothing of the other: they run out there. The
// borders of the pieces are learned from the triangles.
static void ko_seams(KoTex *x) {
    int n = x->size;
    static float seg[KO_UV * 3 + 256][4];
    int ns = 0;
    for (; ns < x->ncut; ns++) for (int c = 0; c < 4; c++) seg[ns][c] = x->cut[ns][c] / 4.f;
    for (int i = 0; i < x->nuv; i++) for (int k = 0; k < 3; k++) {
        const int16_t *t = x->uv[i], *a = t + k * 2, *b = t + (k + 1) % 3 * 2, *c = t + (k + 2) % 3 * 2;
        int side = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]), inner = 0;
        if (!side) continue;
        for (int j = 0; j < x->nuv && !inner; j++) for (int m = 0; m < 3; m++) {
            const int16_t *q = x->uv[j], *d = q + m * 2, *e = q + (m + 1) % 3 * 2, *f = q + (m + 2) % 3 * 2;
            if (!((d[0] == a[0] && d[1] == a[1] && e[0] == b[0] && e[1] == b[1]) || (d[0] == b[0] && d[1] == b[1] && e[0] == a[0] && e[1] == a[1]))) continue;
            int o = (b[0] - a[0]) * (f[1] - a[1]) - (b[1] - a[1]) * (f[0] - a[0]);
            if (o && (o > 0) != (side > 0)) inner = 1;
        }
        if (inner || (x == &ko_tex[KO_GOWN] && a[1] > 253 * 4 && b[1] > 253 * 4)) continue;  // the free edge of a skirt keeps its folds
        for (int c_ = 0; c_ < 2; c_++) { seg[ns][c_] = a[c_] / 4.f; seg[ns][2 + c_] = b[c_] / 4.f; }
        ns++;
    }
    for (int v = 0; v < n; v++) for (int u = 0; u < n; u++) {
        int i = v * n + u, k = ko_zone(x, u + 0.5f, v + 0.5f);
        if (!k || x->z[k - 1].kind != KO_FOLD && x->z[k - 1].kind != KO_SKIRT) continue;
        float best = 16;
        for (int s = 0; s < ns; s++) {
            const float *q = seg[s];
            float ex = q[2] - q[0], ey = q[3] - q[1], a = u + 0.5f - q[0], b = v + 0.5f - q[1], t = (a * ex + b * ey) / (ex * ex + ey * ey);
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            a -= t * ex; b -= t * ey;
            best = fminf(best, a * a + b * b);
        }
        x->h[i] = x->raw[i] * am_ease(1.5f, 4.5f, sqrtf(best));  // exactly 0 on the seam itself: up to 1.42 away counts there
    }
}
static void ko_borders(KoTex *x, const RbB *B) {
    if (!x->uv) x->uv = malloc(sizeof(int16_t) * 6 * KO_UV);
    int was = x->nuv;
    for (int i = B->first; i < B->first + B->count; i++) {
        int16_t q[6];
        int old = 0;
        for (int c = 0; c < 3; c++) { q[c * 2] = (int16_t)lrintf(rb_t[i].v[c].u * x->size * 4); q[c * 2 + 1] = (int16_t)lrintf(rb_t[i].v[c].v * x->size * 4); }
        for (int j = 0; j < x->nuv && !old; j++) old = !memcmp(x->uv[j], q, 12);
        if (!old && x->nuv < KO_UV) memcpy(x->uv[x->nuv++], q, 12);
    }
    int cuts = x->ncut;
    for (int i = B->first; i < B->first + B->count; i++) for (int k = 0; k < 3; k++) {  // a place inside the picture can still be a seam on her
        const Vtx *a = &rb_t[i].v[k], *b = &rb_t[i].v[(k + 1) % 3];
        for (int o = 0; o < rb_nb && x->ncut < 256; o++) {
            if (rb_b[o].ds.tex.addr != B->ds.tex.addr) continue;
            for (int j = rb_b[o].first; j < rb_b[o].first + rb_b[o].count; j++) for (int m = 0; m < 3; m++) {
                const Vtx *c = &rb_t[j].v[m], *d = &rb_t[j].v[(m + 1) % 3];
                if (!am_near(a->wp, d->wp) || !am_near(b->wp, c->wp)) { const Vtx *e = c; c = d; d = e; if (!am_near(a->wp, d->wp) || !am_near(b->wp, c->wp)) continue; }
                if (fabsf(a->u - d->u) + fabsf(a->v - d->v) < 0.003f && fabsf(b->u - c->u) + fabsf(b->v - c->v) < 0.003f) continue;
                int16_t q[4] = { (int16_t)lrintf(a->u * x->size * 4), (int16_t)lrintf(a->v * x->size * 4), (int16_t)lrintf(b->u * x->size * 4), (int16_t)lrintf(b->v * x->size * 4) };
                int old = q[0] == q[2] && q[1] == q[3];
                for (int n = 0; n < x->ncut && !old; n++) old = !memcmp(x->cut[n], q, 8) || (x->cut[n][0] == q[2] && x->cut[n][1] == q[3] && x->cut[n][2] == q[0] && x->cut[n][3] == q[1]);
                if (!old && x->ncut < 256) memcpy(x->cut[x->ncut++], q, 8);
            }
        }
    }
    if (x->nuv != was || x->ncut != cuts) { x->calm = 0; ko_seams(x); } else x->calm++;
}
static float ko_h(const KoTex *x, const KoZone *z, float u, float v) {  // metres
    int n = x->size;
    float a = u - 0.5f, b = v - 0.5f;
    a = a < 0 ? 0 : a > n - 1.001f ? n - 1.001f : a; b = b < 0 ? 0 : b > n - 1.001f ? n - 1.001f : b;
    int i = (int)a, j = (int)b;
    a -= i; b -= j;
    const float *p = &x->h[j * n + i];
    float h = (p[0] * (1 - a) + p[1] * a) * (1 - b) + (p[n] * (1 - a) + p[n + 1] * a) * b;
    if (KO_FOLDS(z)) {  // her outline stays: folds go in rather than out
        h *= am_ease(0, 4, u - z->u0) * am_ease(0, 4, z->u1 - u) * am_ease(0, 4, v - z->v0) * (z->v1 > n ? 1 : am_ease(0, 4, z->v1 - v));
        if (h > 0) h *= z->kind == KO_SKIRT ? 0.8f : 0.45f;
    }
    return h * z->amp;
}
static _Thread_local const KoLayer *ko_now;  // the layer being drawn
static float ko_fade(float v) { const float *f = ko_now->fade; return am_ease(f[0], f[1], v) * (1 - am_ease(f[2], f[3], v)); }
static float ko_scale(float v) { return ko_now ? ko_fade(v) : -1; }  // -1: not one of these layers
static float ko_in(const KoLayer *l, float u, float v) { float d = am_inside(&l->l, u, v); return l->inv ? -d : d; }
static void ko_tri(const Vtx *a, const Vtx *b, const Vtx *c, int both) {
    if (!both) { am_face(a, b, c); return; }
    Vtx v[3] = { *a, *b, *c };
    draw_tri_clip(&v[0], &v[1], &v[2], 0, 0, &v[2]);
}
static void ko_boxes(void) {
    for (int x = 0; x < KO_N; x++) for (int q = 0; q < ko_tex[x].nl; q++) {
        KoLayer *K = &ko_tex[x].l[q];
        if (K->inv) { K->l.lo[0] = -9; K->l.hi[0] = 93.5f; K->l.lo[1] = 194; K->l.hi[1] = 270; } else am_box(&K->l);
    }
}
// a small triangle of hers; zone: of the game's triangle it is part of. 1: drawn, 0: its own surface is still to be drawn
static int ko_draw(int tex, int zone, const Vtx *x, const Vtx *y, const Vtx *z, int fine) {
    if (tex == KO_ROSE && (zone == 1 || (x->u * 128 > 56 && x->u * 128 < 102 && x->v * 128 < 41))) return 1;  // remaster_jewel.inc builds it petal by petal
    KoTex *X = &ko_tex[tex];
    const KoZone *Z = zone ? &X->z[zone - 1] : NULL;
    AmP g[45], w[45];
    Vtx o[45];
    float d[32][45], shade[45];
    float n = (float)X->size, u[3] = { x->u * n, y->u * n, z->u * n }, v[3] = { x->v * n, y->v * n, z->v * n };
    float cu = (u[0] + u[1] + u[2]) / 3, cv = (v[0] + v[1] + v[2]) / 3, far_ = 0;
    int on[32], non = 0, edge = 0;
    for (int i = 0; i < 3; i++) far_ = fmaxf(far_, hypotf(u[i] - cu, v[i] - cv));
    for (int q = 0; q < X->nl && q < 32; q++) {
        KoLayer *K = &X->l[q];
        AmLayer *l = &K->l;
        if (K->zone && K->zone != zone) continue;
        const float room = 4 + l->thick * 250;  // beside a layer it is darker
        if (cu + far_ < l->lo[0] - room || cu - far_ > l->hi[0] + room || cv + far_ < l->lo[1] - room || cv - far_ > l->hi[1] + room) continue;
        if (K->inv && (cu > 93.5f || cv < 194)) continue;
        float in = ko_in(K, cu, cv);
        if (in + far_ <= -room) continue;
        if (in - far_ < l->round) edge = 1;
        on[non++] = q;
    }
    if (!Z && !non) return 0;
    int m = !Z ? 1 : tex <= KO_MAID && Z->kind == KO_SKIRT ? 8 : tex <= KO_MAID && Z->kind == KO_FOLD ? 6 : Z->k, both = Z && Z->open;
    if (Z) m = (int)ceilf(m * fine / 4.f);  // farther away it need not be so fine; the same for all folds of a costume, or tiny holes open between two triangles
    else if (edge) m = far_ < 5 && fine < 3 ? 3 : fine;
    int whole = !Z;  // its own surface stays in one piece, only the shade beside a layer is laid over it
    m = m < 1 ? 1 : m > 8 ? 8 : m;
    AmP c[3] = { { *x, 0 }, { *y, 0 }, { *z, 0 } };
    float e[3], f[3], gu[3] = { 0 }, gv[3] = { 0 }, u1 = u[1] - u[0], u2 = u[2] - u[0], v1 = v[1] - v[0], v2 = v[2] - v[0];
    for (int i = 0; i < 3; i++) { e[i] = y->wp[i] - x->wp[i]; f[i] = z->wp[i] - x->wp[i]; }
    float ee = dot3(e, e), ef = dot3(e, f), ff = dot3(f, f), det = ee * ff - ef * ef;
    if (det > 1e-20f) for (int i = 0; i < 3; i++) { gu[i] = ((ff * u1 - ef * u2) * e[i] + (ee * u2 - ef * u1) * f[i]) / det; gv[i] = ((ff * v1 - ef * v2) * e[i] + (ee * v2 - ef * v1) * f[i]) / det; }
    for (int i = 0; i <= m; i++) for (int j = 0; j <= i; j++) {
        AmP a, b, *q = &g[rb_at(i, j)];
        am_mix(&c[0], &c[1], (float)i / m, &a); am_mix(&c[0], &c[2], (float)i / m, &b);
        am_mix(&a, &b, i ? (float)j / i : 0, q);
    }
    int num = (m + 1) * (m + 2) / 2, was = g_rm_nrm, puff = Z && Z->kind == KO_PUFF;
    for (int side = 0; side < (puff ? 2 : 1); side++) {
        float s = side ? -1.f : 1.f;
        for (int i = 0; i < num; i++) {
            AmP *q = &g[i];
            float U = q->v.u * n, V = q->v.v * n, h = 0, sway = 0, nn[3] = { q->v.wn[0] * s, q->v.wn[1] * s, q->v.wn[2] * s };
            if (Z && det > 1e-20f) {
                float r = 0.6f, du = (ko_h(X, Z, U + r, V) - ko_h(X, Z, U - r, V)) / (2 * r), dv = (ko_h(X, Z, U, V + r) - ko_h(X, Z, U, V - r)) / (2 * r);
                h = ko_h(X, Z, U, V);
                for (int k = 0; k < 3; k++) nn[k] -= (tex == KO_GOWN && Z->kind == KO_SKIRT ? 1.4f : KO_FOLDS(Z) ? 0.85f : 1.0f) * (du * gu[k] + dv * gv[k]);
                if (puff && (Z->wave > 0 || Z->lift > 0)) {
                    sway = ko_wave(X, U, V);
                    du = (ko_wave(X, U + 0.8f, V) - ko_wave(X, U - 0.8f, V)) / 1.6f; dv = (ko_wave(X, U, V + 0.8f) - ko_wave(X, U, V - 0.8f)) / 1.6f;
                    for (int k = 0; k < 3; k++) nn[k] -= s * (du * gu[k] + dv * gv[k]);
                }
            }
            float dark = 0;
            for (int k = 0; k < non; k++) {
                const KoLayer *K = &X->l[on[k]];
                d[k][i] = ko_in(K, U, V);
                ko_now = K;
                if (d[k][i] < 0) dark = fmaxf(dark, (1 - am_ease(0, K->mat == 2 || K->mat == 3 ? 3.4f : 3.2f + K->l.thick * 250, -d[k][i])) * ko_fade(V) * (K->mat == 3 ? 0.9f : fminf(K->l.thick / 0.004f, 1)));  // a chain lies close: narrow and clear
            }
            am_put(q, h * s + sway, nn, &o[i]);
            float deep = 1;  // light hardly reaches into a valley, nor below the apron
            if (tex == KO_GOWN && Z && Z->kind == KO_SKIRT) deep = h < 0 ? 1 - 0.50f * am_ease(0.05f, 0.95f, -h / Z->amp) : 1 + 0.10f * h / Z->amp;
            if (tex == KO_GOWN && Z && Z->kind == KO_SKIRT) { int gu = (int)U, gv = (int)V; if (gu >= 0 && gv >= 0 && gu < 256 && gv < 256) deep *= ko_gloss[gv * 256 + gu]; }
            if (tex == KO_MAID && Z && Z->kind == KO_SKIRT && ko_cards) deep = 1 - 0.62f * ko_under(q->v.wp);
            if (tex == KO_MAID && Z && Z->kind == KO_SKIRT) deep *= h < 0 ? 1 - 0.45f * am_ease(0.05f, 0.8f, -h / Z->amp) : 1 + 0.55f * am_ease(0.05f, 0.8f, h / Z->amp);  // black cloth shows a fold only by its lit ridge
            if (deep != 1) { o[i].r *= deep; o[i].g *= deep; o[i].b *= deep; for (int k = 0; k < 3; k++) o[i].base[k] *= deep; }
            shade[i] = 0;
            w[i].v = o[i]; w[i].d = 0; memcpy(w[i].way, q->v.wn, 12);  // a thick layer that rose from the slopes of the folds would cut itself in the valleys
            float l = 1 - 0.34f * dark;
            shade[i] = dark;
            if (whole && dark > 0) am_put(q, 0.0003f, nn, &o[i]);
            int bare = tex == KO_GOWN && ((V < 49.5f && U < 38) || (V < 43 && U > 98 && U < 133));  // skin: the light that gets below lace and chain comes back warm
            float l1 = bare ? 1 - 0.42f * dark : l, l2 = bare ? 1 - 0.46f * dark : l;
            if (bare) l = 1 - 0.28f * dark;
            o[i].r *= l; o[i].g *= l1; o[i].b *= l2; o[i].base[0] *= l; o[i].base[1] *= l1; o[i].base[2] *= l2;
        }
        for (int t[3], k = 0; rb_sub(m, k, t); k++) {
            if (whole && shade[t[0]] + shade[t[1]] + shade[t[2]] <= 0) continue;
            ko_tri(&o[t[0]], &o[t[1]], &o[t[2]], both && !puff);
        }
    }
    for (int q = 0; q < non; q++) {
        const KoLayer *K = &X->l[on[q]];
        int any = 0;
        for (int i = 0; i < num; i++) { w[i].d = d[q][i]; any |= w[i].d > 0; }
        if (!any) continue;
        ko_now = K;
        if (K->mat) g_rm_nrm = 1 + K->mat;
        for (int t[3], k = 0; rb_sub(m, k, t); k++) { AmP p[3] = { w[t[0]], w[t[1]], w[t[2]] }; am_layer_tri(&K->l, p); }
        g_rm_nrm = was;
    }
    ko_now = NULL;
    return !whole;
}
// what her parts are made of. 1: it is one of these pictures
static int ko_note(RbB *B, uint64_t id, float px) {
    int x = 0, end = B->first + B->count;
    while (x < KO_N && ko_tex[x].id != id) x++;
    if (x == KO_N || B->ds.tex.w != ko_tex[x].size) return 0;
    KoTex *X = &ko_tex[x];
    if (!X->raw) { g_ds = B->ds; rb_clut_use(rb_clut[B->clut], rb_clut_of[B->clut]); ko_learn(X); }
    if (X->calm < 300) ko_borders(X, B);
    B->ko = 1 + x;
    B->kk = px > 1000 ? 4 : px > 500 ? 3 : px > 250 ? 2 : 1;
    B->rel = 0;
    for (int i = B->first; i < end; i++) {
        RbT *t = &rb_t[i];
        float s = X->size / 3.f, u = (t->v[0].u + t->v[1].u + t->v[2].u) * s, v = (t->v[0].v + t->v[1].v + t->v[2].v) * s;
        t->zone = ko_zone(X, u, v);
        int m = AM_COTTON;
        if (x == KO_GOWN) m = u > 174 && u < 203 && v < 66 ? AM_SHOE : AM_SILK;
        if (x == KO_MAID) m = (u < 94 && v > 195) || (u > 92 && u < 134 && v < 20) ? AM_SHOE : AM_COTTON;
        if (x == KO_BLOND) m = t->zone > 2 ? AM_SATIN : AM_BLOND;
        t->nrm = 1 + m;
        t->body = x <= KO_MAID ? 1 + x : 0;
        t->flat = x == KO_ROSE && (t->zone == 1 || (u > 56 && u < 102 && v < 41));
    }
    if (x == KO_BLOND) B->rel = px > 700 ? -4 : px > 350 ? -3 : px > 200 ? -2 : -1;
    return 1;
}
// The free edges of her clothes: the hem of a skirt goes round, also from one part the game sends to the next.
static struct { float a[3], b[3]; } ko_rim[256];
static int ko_rims;
static void ko_rim_find(void) {
    ko_rims = ko_cards = 0;
    for (int b = 0; b < rb_nb; b++) if (rb_b[b].ko == 2) for (int i = rb_b[b].first; i < rb_b[b].first + rb_b[b].count; i++) if (rb_t[i].zone == 7 && ko_cards < 24) ko_card[ko_cards++] = &rb_t[i];
    for (int b = 0; b < rb_nb; b++) if (rb_b[b].ko == 1 || rb_b[b].ko == 2) for (int i = rb_b[b].first; i < rb_b[b].first + rb_b[b].count; i++) for (int k = 0; k < 3; k++) {
        const RbT *t = &rb_t[i];
        const Vtx *p = &t->v[k], *q = &t->v[(k + 1) % 3];
        if (t->zone != (t->body == 1 ? 1 : 6) || p->v * 256 < (t->body == 1 ? 250 : 190) || q->v * 256 < (t->body == 1 ? 250 : 190) || ko_rims == 256) continue;
        int old = 0;
        for (int j = 0; j < ko_rims; j++) old |= (am_near(ko_rim[j].a, p->wp) && am_near(ko_rim[j].b, q->wp)) || (am_near(ko_rim[j].a, q->wp) && am_near(ko_rim[j].b, p->wp));
        if (!old) { memcpy(ko_rim[ko_rims].a, p->wp, 12); memcpy(ko_rim[ko_rims++].b, q->wp, 12); }
    }
}
static int ko_rim_at(const float *p, const float *q, float *t) {  // the way of the hem at p, towards q
    float e[2][3], l[2];
    int n = 0;
    for (int i = 0; i < ko_rims; i++) {
        int a = am_near(ko_rim[i].a, p), b = am_near(ko_rim[i].b, p);
        if (!a && !b) continue;
        if (n == 2) return 0;
        for (int k = 0; k < 3; k++) e[n][k] = (a ? ko_rim[i].b[k] : ko_rim[i].a[k]) - p[k];
        l[n] = unit3(e[n]); n++;
    }
    if (n != 2 || dot3(e[0], e[1]) > -0.3f) return 0;
    for (int k = 0; k < 3; k++) t[k] = e[0][k] * l[1] - e[1][k] * l[0];
    float d[3] = { q[0] - p[0], q[1] - p[1], q[2] - p[2] };
    if (unit3(t) <= 0) return 0;
    if (dot3(t, d) < 0) for (int k = 0; k < 3; k++) t[k] = -t[k];
    return 1;
}
static int ko_skirted(const RbT *t) { return t->body && t->zone && ko_tex[t->body - 1].z[t->zone - 1].kind == KO_SKIRT; }
static int ko_puffed(const RbT *t, int ko) { return t->zone && ko_tex[ko - 1].z[t->zone - 1].kind == KO_PUFF; }
static int ko_shared(const RbB *B, const float *p, const float *q) {  // does her body go on there in another part the game sends?
    for (int b = 0; b < rb_nb; b++) {
        if (&rb_b[b] == B || rb_b[b].ko != B->ko) continue;
        for (int i = rb_b[b].first; i < rb_b[b].first + rb_b[b].count; i++) for (int k = 0; k < 3; k++) {
            const float *a = rb_t[i].v[k].wp, *c = rb_t[i].v[(k + 1) % 3].wp;
            if ((am_near(a, p) && am_near(c, q)) || (am_near(a, q) && am_near(c, p))) return 1;
        }
    }
    return 0;
}
static int ko_cost(const RbB *B) { return B->ko - 1 <= KO_MAID ? 3 + B->kk * B->kk * 2 : 2 + B->kk * B->kk; }
// The forearm ends in four corners beside the four of the hand, turned against them: it moves onto the hand's border.
static int ko_wrists(int first, int count, int maid, const float *at) {
    int done = 0;
    const Vtx *end[16];
    int ne = 0;
#define KO_EACH for (int b = 0; b < rb_nb; b++) if (rb_b[b].ko == 1 + maid) for (int i = rb_b[b].first; i < rb_b[b].first + rb_b[b].count; i++) for (int c = 0; c < 3; c++)
    (void)first; (void)count;
    KO_EACH {
        const Vtx *v = &rb_t[i].v[c];
        float U = v->u * 256, V = v->v * 256;
        if (!(maid ? U > 47 && U < 87 && fabsf(V - 85.5f) < 0.8f : fabsf(U - 4.6f) < 0.8f && V > 104 && V < 136) || am_dist2(v->wp, at) > 2.25f) continue;
        int old = 0;
        for (int k = 0; k < ne; k++) old |= am_same(end[k]->wp, v->wp);
        if (!old && ne < 16) end[ne++] = v;
    }
    for (int s = 0; s < ne; s++) {
        float p[4][3], mid[3] = { 0 }, q[4][3], hm[3] = { 0 }, ax[3], x[3], y[3];
        int n = 0, nq = 0;
        for (int k = 0; k < ne; k++) if (am_dist2(end[k]->wp, end[s]->wp) < 0.11f * 0.11f) { if (k < s) { n = 9; break; } if (n < 4) memcpy(p[n], end[k]->wp, 12); n++; }
        if (n != 4) continue;
        for (int k = 0; k < 12; k++) mid[k % 3] += p[k / 3][k % 3] / 4;
        // how the arm runs: from the places of its other end
        float o[3] = { 0 };
        int no = 0;
        KO_EACH {
            const Vtx *v = &rb_t[i].v[c];
            float U = v->u * 256, V = v->v * 256;
            if (!(maid ? U > 47 && U < 87 && V > 72 && V < 77 : U > 31 && U < 45 && V > 104 && V < 136) || am_dist2(v->wp, mid) > 0.3f * 0.3f) continue;
            for (int k = 0; k < 3; k++) o[k] += v->wp[k];
            no++;
        }
        if (!no) continue;
        for (int k = 0; k < 3; k++) ax[k] = mid[k] - o[k] / no;
        if (unit3(ax) <= 0) continue;
        // the border of the hand: its four corners nearest to the end of the arm, some of them there twice
        for (int turn = 0; turn < 4; turn++) {
            float best = 0.075f;
            const float *hit = NULL;
            KO_EACH {
                const Vtx *v = &rb_t[i].v[c];
                float U = v->u * 256, V = v->v * 256, w[3];
                if (!(maid ? U > 98 && U < 138 && V > 196 && V < 250 : U > 205 && V < 50)) continue;
                for (int k = 0; k < 3; k++) w[k] = v->wp[k] - mid[k];
                float up = dot3(w, ax), r = sqrtf(fmaxf(dot3(w, w) - up * up, 0)), e = fabsf(up) + fabsf(r - 0.045f) * 0.5f;
                if (r < 0.025f || up < -0.03f || e >= best) continue;
                int old = 0;
                for (int k = 0; k < nq; k++) old |= am_dist2(q[k], v->wp) < 0.02f * 0.02f;
                if (!old) { best = e; hit = v->wp; }
            }
            if (!hit) break;
            memcpy(q[nq++], hit, 12);
        }
        if (nq != 4) continue;
        for (int k = 0; k < 12; k++) hm[k % 3] += q[k / 3][k % 3] / 4;
        if (am_dist2(hm, mid) > 0.04f * 0.04f) continue;
        float t = 0;
        for (int k = 0; k < 3; k++) t += (p[0][k] - mid[k]) * ax[k];
        for (int k = 0; k < 3; k++) x[k] = p[0][k] - mid[k] - t * ax[k];
        if (unit3(x) <= 0) continue;
        am_cross(ax, x, y);
        // the turn that fits all four together
        float ang[2][4], best = 1e9f;
        int to[4] = { 0 }, ord[2][4] = { { 0, 1, 2, 3 }, { 0, 1, 2, 3 } };
        for (int w = 0; w < 2; w++) {
            for (int k = 0; k < 4; k++) { float a[3]; for (int r = 0; r < 3; r++) a[r] = w ? q[k][r] - hm[r] : p[k][r] - mid[r]; ang[w][k] = atan2f(dot3(a, y), dot3(a, x)); }
            for (int a = 0; a < 4; a++) for (int b = a + 1; b < 4; b++) if (ang[w][ord[w][b]] < ang[w][ord[w][a]]) { int z = ord[w][a]; ord[w][a] = ord[w][b]; ord[w][b] = z; }
        }
        for (int r = 0; r < 4; r++) {
            float sum = 0;
            for (int k = 0; k < 4; k++) { float h = remainderf(ang[1][ord[1][(k + r) & 3]] - ang[0][ord[0][k]] - 0.35f, 6.2831853f); sum += h * h; }
            if (sum < best) { best = sum; for (int k = 0; k < 4; k++) to[ord[0][k]] = ord[1][(k + r) & 3]; }
        }
        float nn[4][3];
        for (int k = 0; k < 4; k++) {
            float up = 0;
            for (int r = 0; r < 3; r++) up += (q[k][r] - hm[r]) * ax[r];
            for (int r = 0; r < 3; r++) nn[k][r] = q[k][r] - hm[r] - up * ax[r];
            unit3(nn[k]);
        }
        KO_EACH {
            Vtx *v = &rb_t[i].v[c];
            float U = v->u * 256, V = v->v * 256;
            int hand = maid ? U > 98 && U < 138 && V > 196 && V < 250 : U > 205 && V < 50, near_ = am_dist2(v->wp, mid) < 0.12f * 0.12f, k = 0;
            if (!near_) continue;
            if (hand) { while (k < 4 && am_dist2(v->wp, q[k]) >= 0.006f * 0.006f) k++; }
            else { int j = 0; while (j < 4 && !am_same(v->wp, p[j])) j++; k = j < 4 ? to[j] : 4; }
            if (k == 4) continue;
            memcpy(v->wp, q[k], 12); memcpy(v->wn, nn[k], 12);
            for (int r = 0; r < 4; r++) (&v->x)[r] = q[k][0] * rk_c.clip[r][0] + q[k][1] * rk_c.clip[r][1] + q[k][2] * rk_c.clip[r][2] + rk_c.clip[r][3];
        }
        done++;
    }
#undef KO_EACH
    return done;
}
