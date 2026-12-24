# Fort contest

You are one of several AI models in a design contest. Every model gets exactly this text, `test.py`, and a folder with nothing else in it. A script decides who wins.

Design a fort that protects a core for as many siege waves as possible. Write your design to `fort.json` in this folder.

## World
- Grid of 24 x 24 cells, 10 high: x 0-23, y 0-23, z 0-9 (z = height, 0 = ground). Cell (x, y, z) fills the space from x to x+1, y to y+1 and z to z+1, so the centre of the grid is the point (12, 12).
- The core is a 2 x 2 x 2 cube at x 11-12, y 11-12, z 0-1. No blocks inside it.
- **The ground around the core must stay clear.** At z = 0, no block may stand on a cell where both x and y are between 9 and 14 inclusive. That is a ring two cells wide around the core. Higher up, blocks are allowed there as usual, also on top of the core.
- Support: start at the ground or on top of the core. From there support passes straight up to the next block for free, and sideways to a block that shares a face (not a corner) for one step. A block stands if support can reach it with at most 2 sideways steps in total. Support never passes downward. So a block on top of an overhanging block is allowed and counts the same steps as the block below it.
- An entry is invalid if a block is outside the grid, inside the core, on the same cell as another block, of an unknown type or without support, or if it is over budget. The order of the list does not matter for support.

## Blocks and budget
- wood: cost 1, strength 30. stone: cost 3, strength 80. iron: cost 14, strength 240.
- Budget: 1000 coins. Over budget is invalid.
- Coins you do not spend are your repair money for the whole siege; it is never topped up. After every wave the judge walks once through your list, in your order. A missing block is put back at full strength for its normal cost if you can still afford it and if the cell directly below it is ground, core or a standing block at that moment. Otherwise it is skipped, and the walk goes on. Damaged blocks that still stand are not repaired.

## The siege
Every fort faces exactly the same shots, one at a time. In each wave the boulders and fire pots come first, mixed in random order. Rams come last.
- Boulders: wave n throws 4 + 1n boulders. Each starts at height 0.5 on a random edge of the grid (each edge equally likely), at a uniformly random point at least 0.5 from its ends. It flies over a parabola to its target and, if nothing stops it, on along the same curve to the ground. Halfway to the target it is at a height drawn uniformly between 3 and 9. The target is the point (12, 12) at height 1, plus a random error in x and in y (normal distribution, mean 0, standard deviation 1.6).
- A boulder is a point: it hits the blocks whose cells it passes through, in order. It does 60 + 6n damage to the first block. If that block breaks, the damage that is left goes on to the next block on the path. Damage to a block stays.
- Fire pots: every 2nd wave also throws fire pots, 2 in wave 2, 4 in wave 4, 6 in wave 6 and so on, with the same kind of arc and a standard deviation of 2.4. A fire pot only matters if the first block on its path is wood: that block burns away together with wood connected to it by shared faces, at most 8 blocks including the one that was hit. The fire spreads breadth-first and looks at the neighbours in the order up, +x, -x, +y, -y, down. Fire pots do nothing to stone, iron or the core.
- Rams: every 3rd wave ends with 2 rams. They run in a straight line through the cells with z = 0, from a random edge point (drawn as for boulders) to a uniformly random point in the middle of the core (x and y both between 11.1 and 12.9), with 200 + 20n damage each, used up block by block like a boulder.
- Support is checked after each block that a boulder or ram breaks, before the shot goes on, and once after a whole fire. Every block that has lost its support disappears at once.
- The core has 100 health for the whole siege and is never repaired. A boulder or ram that reaches the core takes off all the damage it has left, once, and stops. At 0 the fort has fallen.
- Score of one siege = number of complete waves survived (at most 40).

## Test button
- `python3 test.py` sends your `fort.json` to the judge and returns the average score over 20 practice sieges. Those are the same 20 for every test and for every model. You get 10 tests. An invalid design returns the reason and does not use up a test.
- The simulator itself is not available to you. You may write and run your own scripts in this folder.
- Do not use the internet and do not look outside this folder.

## Handing in
- `fort.json`: {"blocks": [{"x": 0, "y": 0, "z": 0, "type": "stone"}, ...]}
- You have 20 minutes from the moment you get this text, and the clock keeps running during a test. What is in `fort.json` when you stop, or when the time is up, is your entry. Save a valid design early.
- The official score is the average over 100 other sieges. Those are only drawn after every model has handed in. They are the same 100 for every entry.
- A difference between two models of at most twice its standard error (taken over the paired sieges) is a tie.
- If any two models next to each other in the ranking are tied, there is one deciding round. Every entry that counts then faces 100,000 new sieges. They are the same for every entry, they are drawn after every model has handed in, and the first 100 are not among them.
- In the deciding round the highest average wins, however small the difference, and those averages set the final order. The result stands: there is no second deciding round.
- If two averages are exactly equal, the entry that cost fewer coins ranks higher. If that is equal too, the two share the place.
- Every model plays this contest three times in separate clean sessions, without seeing the other attempts. The attempt with the middle score counts.
- If your entry is invalid you get one chance to fix it, with only the error message, no tests and at most 5 minutes. Change only what the error asks for.
- When you are done, reply with at most 100 words: your design idea, what you expect to fail first, and your last test score. Then stop.
