// Materials of Laguna Beach, by the checksum of the texture (as in the names of texture packs; --texdump writes the
// list). Kind: 0 scenery with painted light, 1 lit by the game, 2 water, 3 light on the water, 
// 6 not drawn (painted shadows), 8 as the game draws it (clouds, far mountains). Relief, roughness, shine, light shining through, 1 = other places use it as well, rounder shapes (smallest cosine between two faces of the curve, 0 = leave the corners).
static const RmMat rm_mats[] = {
    { 0x009bfae218e92ac9ull, 0, 0.70f, 0.80f, 0.20f, 0.80f },  // banner
    { 0x010dc4ff4e72405eull, 0, 0.60f, 0.80f, 0.20f, 0.20f },  // coral
    { 0x033b530e7f344c7full, 0, 1.00f, 0.75f, 0.30f, 0.00f },  // post
    { 0x07dffded0707aad9ull, 0, 0.40f, 0.35f, 0.90f, 0.00f, 0, RM_BOAT },  // boats
    { 0x090c3308bfd8cf5eull, 0, 0.60f, 0.80f, 0.20f, 0.20f },  // coral
    { 0x097a0dc9f003b85full, 0, 1.00f, 0.70f, 0.35f, 0.00f },  // house wall
    { 0x0a8c61b14d2dc698ull, 0, 0.80f, 0.95f, 0.05f, 0.00f },  // sand
    { 0x1706e8d5061a9409ull, 0, 0.80f, 0.85f, 0.15f, 0.90f, 0, 0.40f },  // red flag
    { 0x1723691163e024f3ull, 0, 1.50f, 0.90f, 0.15f, 0.00f },  // rock
    { 0x1804843523ed248cull, 0, 0.80f, 0.85f, 0.15f, 0.90f, 0, 0.40f },  // yellow flag
    { 0x1d16c1813e4e752dull, 3, 0.00f, 1.00f, 0.00f, 0.00f },  // foam
    { 0x3381408e5844c5beull, 0, 0.80f, 0.50f, 0.60f, 0.00f, 1 },  // net tape
    { 0x51ed7871f34d002dull, 1, 0.10f, 0.24f, 1.10f, 1.00f, 2, 0.50f },  // racket (shared 2: own pictures, "through" is their number): frame,
    { 0x15665b0efe292946ull, 1, 0.90f, 0.78f, 0.25f, 2.00f, 2, 0.50f },  // grip,
    { 0xb578544084d75e84ull, 1, 0.35f, 0.42f, 0.60f, 3.00f, 2, 0.50f },  // strings
    { 0x23e3bdd9b3c1f886ull, 1, 0.20f, 0.50f, 0.40f, 0.00f, 1 },  // the ball
    { 0x34492ff30bed1575ull, 0, 1.30f, 0.85f, 0.20f, 0.00f },  // temple wall
    { 0x39afa85c765b8603ull, 3, 0.00f, 1.00f, 1.00f, 0.00f },  // light on water
    { 0x3bccd25b94ea5f13ull, 0, 0.30f, 0.60f, 0.35f, 0.90f },  // bush
    { 0x44fee57f54dbe213ull, 0, 0.60f, 0.70f, 0.35f, 0.00f },  // thin planks
    { 0x488e745bde896e46ull, 0, 0.40f, 0.50f, 0.50f, 0.90f },  // palm leaf
    { 0x4906132419d60043ull, 0, 0.40f, 0.50f, 0.50f, 0.90f },  // palm leaf
    { 0x4a520328136fff07ull, 0, 0.30f, 0.70f, 0.20f, 0.90f },  // reeds
    { 0x4adf56a7a6edf5faull, 1, 0.30f, 0.60f, 0.35f, 0.90f },  // leaves
    { 0x5509a906453225f7ull, 1, 1.20f, 0.95f, 0.05f, 0.20f },  // earth in the pot
    { 0x5eade1312fa29c15ull, 0, 0.70f, 0.50f, 0.60f, 0.00f },  // painted wood
    { 0x60f163ef1dba92dbull, 0, 1.20f, 0.95f, 0.05f, 0.20f },  // grass
    { 0x6264bf31b7dcd289ull, 0, 0.80f, 0.60f, 0.50f, 0.00f },  // plank
    { 0x630e2f5eb5d04832ull, 0, 0.70f, 0.62f, 0.55f, 0.00f },  // deck planks
    { 0x677e5c0f9f742701ull, 0, 1.00f, 0.70f, 0.35f, 0.00f },  // house front
    { 0x68a4ef6cfe887530ull, 6, 0.00f, 1.00f, 0.00f, 0.00f },  // painted shadows on the deck
    { 0x6f114ccf4e07ef7cull, 1, 0.70f, 0.85f, 0.15f, 0.80f, 0, 0.50f },  // yellow umbrella
    { 0x717fc9025781ef51ull, 8, 0.00f, 1.00f, 0.00f, 0.00f },  // cloud
    { 0x717fc902b6f1ee8cull, 8, 0.00f, 1.00f, 0.00f, 0.00f },  // cloud
    { 0x717fc902dce5e37dull, 8, 0.00f, 1.00f, 0.00f, 0.00f },  // cloud
    { 0x717fc902fd1753d1ull, 8, 0.00f, 1.00f, 0.00f, 0.00f },  // cloud
    { 0x75ed644feacd7944ull, 0, 0.30f, 0.70f, 0.20f, 0.80f },  // tree
    { 0x796db9c60c678a42ull, 1, 0.70f, 0.85f, 0.15f, 0.80f, 0, 0.50f },  // white umbrella
    { 0x7cd3f0167ea34e86ull, 0, 0.00f, 0.70f, 0.20f, 0.30f, 1 },  // net
    { 0x7faf00281b2b3fc6ull, 0, 0.15f, 0.28f, 0.75f, 0.00f, 0, 0.50f },  // surfboards
    { 0x90abe2d78708e0f0ull, 0, 0.60f, 0.80f, 0.20f, 0.20f },  // coral
    { 0x947b0959a890d686ull, 0, 0.25f, 0.30f, 0.60f, 0.30f, 0, 0.50f },  // orange board
    { 0x9ee257d2dd198671ull, 0, 0.80f, 0.85f, 0.10f, 0.00f },  // pagoda
    { 0xa114c87a1faf2dd7ull, 0, 1.30f, 0.85f, 0.20f, 0.00f },  // temple relief
    { 0xa154a231ba8cec7full, 0, 1.00f, 0.75f, 0.30f, 0.00f },  // post with rope
    { 0xa379f17bf32e611dull, 0, 1.10f, 0.70f, 0.35f, 0.00f },  // boards
    { 0xa73f11e939e6a64aull, 0, 1.30f, 0.85f, 0.20f, 0.00f },  // temple edge
    { 0xa935813837fb9fa3ull, 0, 1.20f, 0.80f, 0.25f, 0.00f },  // carved post
    { 0xab25f3df45379455ull, 0, 1.40f, 0.90f, 0.15f, 0.00f },  // coral rock
    { 0xadde0b424d9d2fbeull, 0, 1.40f, 0.85f, 0.15f, 0.00f, 0, 0.40f },  // rope
    { 0xaff059b487cd3c87ull, 0, 1.40f, 0.90f, 0.10f, 0.00f, 0, 0.40f },  // bark
    { 0xb21368ee3c32a2e2ull, 0, 0.40f, 0.80f, 0.10f, 0.60f },  // jungle
    { 0xb8e3291e222b4be3ull, 0, 0.60f, 0.80f, 0.20f, 0.20f },  // coral
    { 0x02adbab93f10cd94ull, 8, 0.00f, 1.00f, 0.00f, 0.00f, 1 },  // coin of the toss
    { 0xf4ca60bb4c3ba1f8ull, 8, 0.00f, 1.00f, 0.00f, 0.00f, 1 },  // its shine
    { 0xbc26399b03052667ull, 6, 0.00f, 1.00f, 0.00f, 0.00f, 1 },  // painted shadow of a player
    { 0xc1ed7257e6dcb5b6ull, 0, 0.50f, 0.30f, 1.20f, 0.00f, 0, 0.40f },  // fish
    { 0xc67d19a74acf34d8ull, 0, 0.60f, 0.35f, 0.80f, 0.00f, 0, RM_BOAT },  // painted boat
    { 0xceac8055bb163b86ull, 0, 1.20f, 0.85f, 0.20f, 0.00f },  // temple side
    { 0xd29d24aae1cdaa86ull, 0, 1.30f, 0.85f, 0.20f, 0.00f },  // temple figure
    { 0xd468fc604371b586ull, 8, 0.00f, 1.00f, 0.00f, 0.00f },  // mountains
    { 0xd6f29a658dbe2799ull, 0, 0.60f, 0.80f, 0.20f, 0.20f },  // coral
    { 0xd7ce0736f1615236ull, 0, 1.00f, 0.85f, 0.20f, 0.00f },  // temple base
    { 0xd9c8a2ec589106d2ull, 8, 0.00f, 1.00f, 0.00f, 0.00f },  // island
    { 0xdbb777a73790b4e1ull, 0, 0.60f, 0.80f, 0.20f, 0.20f },  // coral
    { 0xdd8822597a60cdf7ull, 0, 1.30f, 0.85f, 0.20f, 0.00f },  // temple panel
    { 0xdfff8340695b9aa2ull, 2, 0.00f, 0.10f, 1.00f, 0.00f },  // water
    { 0xebcdbc566ccc086aull, 1, 0.90f, 0.60f, 0.50f, 0.00f },  // umpire chair slats
    { 0xed1b3923e70c3ca8ull, 0, 0.70f, 0.58f, 0.60f, 0.00f },  // court
    { 0xf13962a707d7fa5bull, 1, 1.00f, 0.55f, 0.70f, 0.00f, 0, 0.40f },  // pot
    { 0xf4877fa3b7f4c96aull, 0, 1.40f, 0.85f, 0.20f, 0.00f },  // dark rock
    { 0xf510eeb2087bea7full, 0, 0.60f, 0.80f, 0.20f, 0.20f },  // coral
};
