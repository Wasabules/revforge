/** Générateur déterministe, pour que deux passages donnent la même image et que les tests ne dépendent pas du hasard. */
export class GasRandom {
  private state: number;
  constructor(seed = 0x2f6e2b1) {
    this.state = seed;
  }
  next(): number {
    let x = this.state;
    x ^= x << 13;
    x ^= x >>> 17;
    x ^= x << 5;
    this.state = x | 0;
    return (x >>> 0) / 4294967296;
  }
}
