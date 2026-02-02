#ifndef SECP256K1H
#define SECP256K1H

#include "Point.h"
#include <string>
#include <vector>

#define NUM_GTABLE_CHUNK 16    // number of GTable chunks that are pre-computed and stored in memory
#define NUM_GTABLE_VALUE 65536 // number of GTable values per chunk (all possible states) (2 ^ (bits_per_chunk))

class Secp256K1 {

public:

  Secp256K1();
  void Init();

  Point AddDirect(Point &p1, Point &p2);
  Point DoubleDirect(Point &p);

  Point G;                 // Generator
  Int   order;             // Curve order

  Point GTable[NUM_GTABLE_CHUNK * NUM_GTABLE_VALUE]; // Generator table
};

#endif // SECP256K1H
