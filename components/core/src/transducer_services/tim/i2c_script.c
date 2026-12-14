#include "i2c_script.h"
#include <string.h>

static uint16_t be16(const uint8_t *p) {
  return (uint16_t)((uint16_t)p[0] << 8) | p[1];
}
static uint64_t be64(const uint8_t *p) {
  uint64_t v = 0;
  for (int i = 0; i < 8; i++)
    v = (v << 8) | p[i];
  return v;
}
static uint64_t fold(const uint8_t *p, uint16_t n) {
  uint64_t v = 0;
  while (n--)
    v = (v << 8) | *p++;
  return v;
}
static int reg_ok(uint8_t r) { return r < I2C_SCRIPT_REGISTER_COUNT; }
static uint64_t mask_for(uint8_t w) {
  return w == 64 ? UINT64_MAX : ((UINT64_C(1) << w) - 1u);
}
static uint64_t reflect(uint64_t v, uint8_t w) {
  uint64_t r = 0;
  while (w--) {
    r = (r << 1) | (v & 1u);
    v >>= 1;
  }
  return r;
}

/* Complete encoded size, including opcode. poll_form omits READ's output
 * selector. */
static int insn_size(const uint8_t *p, uint16_t avail, int poll_form) {
  if (!avail)
    return I2C_SCRIPT_ERR_FORMAT;
  uint32_t n = 0;
  switch (p[0]) {
  case I2C_SCRIPT_OP_LOAD:
    n = 10;
    break;
  case I2C_SCRIPT_OP_MOV:
  case I2C_SCRIPT_OP_AND:
  case I2C_SCRIPT_OP_OR:
  case I2C_SCRIPT_OP_XOR:
  case I2C_SCRIPT_OP_NOT:
  case I2C_SCRIPT_OP_SHIFT_L:
  case I2C_SCRIPT_OP_SHIFT_R:
  case I2C_SCRIPT_OP_BSWAP:
    n = 3;
    break;
  case I2C_SCRIPT_OP_WRITE:
    if (avail < 4)
      return I2C_SCRIPT_ERR_FORMAT;
    n = 4u + be16(p + 2);
    break;
  case I2C_SCRIPT_OP_READ:
    n = poll_form ? 4u : 5u;
    break;
  case I2C_SCRIPT_OP_WRITE_READ: {
    uint8_t q = poll_form ? 2u : 3u;
    if (avail < q + 2u)
      return I2C_SCRIPT_ERR_FORMAT;
    n = q + 4u + be16(p + q);
    break;
  }
  case I2C_SCRIPT_OP_VERIFY:
    if (avail < 7)
      return I2C_SCRIPT_ERR_FORMAT;
    if (p[2] == I2C_SCRIPT_VERIFY_CRC)
      n = 32;
    else if (p[2] == I2C_SCRIPT_VERIFY_SUM || p[2] == I2C_SCRIPT_VERIFY_XOR)
      n = 16;
    else if (p[2] == I2C_SCRIPT_VERIFY_FLETCHER)
      n = 24;
    else
      return I2C_SCRIPT_ERR_FORMAT;
    break;
  case I2C_SCRIPT_OP_WAIT:
    n = 3;
    break;
  case I2C_SCRIPT_OP_POLL: {
    if (poll_form || avail < 6)
      return I2C_SCRIPT_ERR_FORMAT;
    uint8_t cp = p[1] == I2C_SCRIPT_POLL_ACK             ? 0
                 : p[1] == I2C_SCRIPT_POLL_GREATER_EQUAL ? 8
                 : p[1] == I2C_SCRIPT_POLL_MASK_EQ       ? 16
                                                         : 0xff;
    if (cp == 0xff || avail < 6u + cp)
      return I2C_SCRIPT_ERR_FORMAT;
    int z = insn_size(p + 6u + cp, (uint16_t)(avail - 6u - cp), 1);
    if (z < 0)
      return z;
    n = 6u + cp + (uint32_t)z;
    break;
  }
  case I2C_SCRIPT_OP_END:
    n = 2;
    break;
  default:
    return I2C_SCRIPT_ERR_FORMAT;
  }
  return n <= avail && n <= UINT16_MAX ? (int)n : I2C_SCRIPT_ERR_FORMAT;
}

static int receive(i2c_script_context_t *c, const i2c_script_ops_t *ops,
                   uint8_t target, uint8_t dev, const uint8_t *w, uint16_t wn,
                   uint16_t rn, int combined) {
  if (dev > 0x7f)
    return I2C_SCRIPT_ERR_FORMAT;
  uint8_t tmp[8], *dst;
  uint16_t off = 0;
  if (reg_ok(target)) {
    if (!rn || rn > 8)
      return I2C_SCRIPT_ERR_FORMAT;
    dst = tmp;
  } else if (target == I2C_SCRIPT_BUFFER) {
    if (!rn || rn > I2C_SCRIPT_BUFFER_SIZE - c->buffer_len)
      return I2C_SCRIPT_ERR_BUF_FULL;
    off = c->buffer_len;
    dst = c->buffer + off;
  } else
    return I2C_SCRIPT_ERR_FORMAT;
  int rc;
  if (combined) {
    if (!ops->i2c_write_read)
      return I2C_SCRIPT_ERR_UNSUPPORTED;
    rc = ops->i2c_write_read(dev, w, wn, dst, rn);
  } else {
    if (!ops->i2c_read)
      return I2C_SCRIPT_ERR_UNSUPPORTED;
    rc = ops->i2c_read(dev, dst, rn);
  }
  if (rc)
    return I2C_SCRIPT_ERR_IO;
  if (reg_ok(target))
    c->registers[target] = fold(dst, rn);
  else
    c->buffer_len = (uint16_t)(c->buffer_len + rn);
  c->last_rx_target = target;
  c->last_rx_offset = off;
  c->last_rx_len = rn;
  c->last_dev_addr = dev;
  c->last_write_data = w;
  c->last_write_len = wn;
  c->has_last_rx = 1;
  return 0;
}

static uint64_t crc_byte(uint64_t crc, uint8_t byte, uint8_t width,
                         uint64_t poly, int refin) {
  uint64_t m = mask_for(width);
  if (refin)
    byte = (uint8_t)reflect(byte, 8);
  if (width >= 8) {
    crc ^= (uint64_t)byte << (width - 8);
    for (int i = 0; i < 8; i++)
      crc = (crc & (UINT64_C(1) << (width - 1))) ? (crc << 1) ^ poly : crc << 1;
  } else
    for (int i = 0; i < 8; i++) {
      uint8_t bit = (byte >> (7 - i)) & 1u, top = (crc >> (width - 1)) & 1u;
      crc = (crc << 1) & m;
      if (top ^ bit)
        crc ^= poly;
    }
  return crc & m;
}

typedef struct {
  uint8_t alg, width, flags;
  uint64_t x, y, xout;
} check_state_t;
static void check_feed(check_state_t *s, const uint8_t *p, uint16_t n) {
  uint64_t m = mask_for(s->width);
  while (n--) {
    uint8_t b = *p++;
    if (s->alg == I2C_SCRIPT_VERIFY_CRC)
      s->x =
          crc_byte(s->x, b, s->width, s->y, s->flags & I2C_SCRIPT_VERIFY_REFIN);
    else if (s->alg == I2C_SCRIPT_VERIFY_SUM)
      s->x = (s->x + b) & m;
    else if (s->alg == I2C_SCRIPT_VERIFY_XOR)
      s->x = (s->x ^ b) & m;
    else {
      s->x = (s->x + b) % m;
      s->y = (s->y + s->x) % m;
    }
  }
}
static uint64_t check_compute(uint8_t alg, uint8_t width, uint64_t initial,
                              uint64_t second, uint64_t xout, uint8_t flags,
                              uint8_t dev, const uint8_t *w, uint16_t wn,
                              const uint8_t *data, uint16_t n) {
  check_state_t s = {
      alg, width, flags, initial & mask_for(width), second & mask_for(width),
      xout};
  if (flags & I2C_SCRIPT_VERIFY_INCLUDE_ADDR) {
    uint8_t a = (uint8_t)(dev << 1);
    check_feed(&s, &a, 1);
  }
  if ((flags & I2C_SCRIPT_VERIFY_INCLUDE_WRITE) && wn)
    check_feed(&s, w, wn);
  if ((flags & I2C_SCRIPT_VERIFY_INCLUDE_ADDR) && wn) {
    uint8_t a = (uint8_t)((dev << 1) | 1u);
    check_feed(&s, &a, 1);
  }
  check_feed(&s, data, n);
  if (alg == I2C_SCRIPT_VERIFY_CRC) {
    if (flags & I2C_SCRIPT_VERIFY_REFOUT)
      s.x = reflect(s.x, width);
    s.x ^= xout;
  } else if (alg == I2C_SCRIPT_VERIFY_SUM) {
    if (flags & I2C_SCRIPT_VERIFY_SUM_ONES_COMP)
      s.x = ~s.x;
    else if (flags & I2C_SCRIPT_VERIFY_SUM_TWOS_COMP)
      s.x = 0u - s.x;
  } else if (alg == I2C_SCRIPT_VERIFY_FLETCHER)
    s.x = (s.y << (width / 2u)) | s.x;
  return s.x & mask_for(width);
}

static int verify(i2c_script_context_t *c, const uint8_t *o) {
  uint8_t src = o[0], alg = o[1], cl = o[4], flags = o[5], width = o[6];
  uint16_t dl = be16(o + 2);
  if (!c->has_last_rx || src != c->last_rx_target || !dl || !cl || cl > 8 ||
      !width || width > 64 || ((flags & 0xc0u) == 0xc0u) ||
      (alg != I2C_SCRIPT_VERIFY_CRC && (flags & 0x23u)))
    return I2C_SCRIPT_ERR_FORMAT;
  uint8_t local[8], *rx;
  uint16_t rn = c->last_rx_len;
  if (reg_ok(src)) {
    if (rn > 8)
      return I2C_SCRIPT_ERR_FORMAT;
    uint64_t v = c->registers[src];
    for (uint16_t i = 0; i < rn; i++)
      local[i] = (uint8_t)(v >> (8u * (rn - 1u - i)));
    rx = local;
  } else if (src == I2C_SCRIPT_BUFFER)
    rx = c->buffer + c->last_rx_offset;
  else
    return I2C_SCRIPT_ERR_FORMAT;
  uint16_t group = (uint16_t)(dl + cl);
  if (rn % group)
    return I2C_SCRIPT_ERR_FORMAT;
  uint64_t initial = be64(o + 7), second = 0, xout = 0;
  if (alg == I2C_SCRIPT_VERIFY_CRC) {
    second = be64(o + 7);
    initial = be64(o + 15);
    xout = be64(o + 23);
  } else if (alg == I2C_SCRIPT_VERIFY_FLETCHER)
    second = be64(o + 15);
  uint16_t dst = 0;
  for (uint16_t pos = 0; pos < rn; pos = (uint16_t)(pos + group)) {
    uint64_t got = 0;
    if (flags & I2C_SCRIPT_VERIFY_CHECK_LE)
      for (uint8_t i = 0; i < cl; i++)
        got |= (uint64_t)rx[pos + dl + i] << (8u * i);
    else
      got = fold(rx + pos + dl, cl);
    if ((flags & I2C_SCRIPT_VERIFY_CRC4_HIGH) && width == 4)
      got >>= 4;
    uint64_t want = check_compute(alg, width, initial, second, xout, flags,
                                  c->last_dev_addr, c->last_write_data,
                                  c->last_write_len, rx + pos, dl);
    if ((got & mask_for(width)) != want)
      return I2C_SCRIPT_ERR_VERIFY;
    memmove(rx + dst, rx + pos, dl);
    dst = (uint16_t)(dst + dl);
  }
  if (reg_ok(src))
    c->registers[src] = fold(rx, dst);
  else {
    uint16_t removed = (uint16_t)(rn - dst);
    uint16_t tail = (uint16_t)(c->buffer_len - c->last_rx_offset - rn);
    memmove(rx + dst, rx + rn, tail);
    c->buffer_len = (uint16_t)(c->buffer_len - removed);
  }
  c->last_rx_len = dst;
  return 0;
}

static int poll_io(const uint8_t *p, const i2c_script_ops_t *ops, uint8_t *rx,
                   uint16_t *rn) {
  uint8_t op = p[0], dev = p[1];
  if (dev > 0x7f)
    return I2C_SCRIPT_ERR_FORMAT;
  *rn = 0;
  if (op == I2C_SCRIPT_OP_WRITE) {
    uint16_t n = be16(p + 2);
    if (!ops->i2c_write)
      return I2C_SCRIPT_ERR_UNSUPPORTED;
    return ops->i2c_write(dev, p + 4, n) ? I2C_SCRIPT_ERR_IO : 0;
  }
  if (op == I2C_SCRIPT_OP_READ) {
    *rn = be16(p + 2);
    if (!*rn || *rn > 8)
      return I2C_SCRIPT_ERR_FORMAT;
    if (!ops->i2c_read)
      return I2C_SCRIPT_ERR_UNSUPPORTED;
    return ops->i2c_read(dev, rx, *rn) ? I2C_SCRIPT_ERR_IO : 0;
  }
  if (op == I2C_SCRIPT_OP_WRITE_READ) {
    uint16_t wn = be16(p + 2);
    *rn = be16(p + 4 + wn);
    if (!*rn || *rn > 8)
      return I2C_SCRIPT_ERR_FORMAT;
    if (!ops->i2c_write_read)
      return I2C_SCRIPT_ERR_UNSUPPORTED;
    return ops->i2c_write_read(dev, p + 4, wn, rx, *rn) ? I2C_SCRIPT_ERR_IO : 0;
  }
  return I2C_SCRIPT_ERR_FORMAT;
}
static int poll_run(const uint8_t *o, const i2c_script_ops_t *ops) {
  uint8_t cond = o[0], cp = cond == I2C_SCRIPT_POLL_ACK             ? 0
                            : cond == I2C_SCRIPT_POLL_GREATER_EQUAL ? 8
                                                                    : 16;
  uint16_t interval = be16(o + 1), timeout = be16(o + 3), elapsed = 0;
  const uint8_t *inner = o + 5 + cp;
  for (;;) {
    uint8_t rx[8];
    uint16_t rn;
    int rc = poll_io(inner, ops, rx, &rn), ok = 0;
    if (cond == I2C_SCRIPT_POLL_ACK)
      ok = rc == 0;
    else {
      if (rc)
        return rc;
      uint64_t v = fold(rx, rn);
      ok = cond == I2C_SCRIPT_POLL_MASK_EQ ? ((v & be64(o + 5)) == be64(o + 13))
                                           : (v >= be64(o + 5));
    }
    if (ok)
      return 0;
    if (elapsed >= timeout || !interval)
      return I2C_SCRIPT_ERR_POLL_TIMEOUT;
    uint16_t wait =
        (uint16_t)((timeout - elapsed) < interval ? timeout - elapsed
                                                  : interval);
    if (!ops->delay_ms)
      return I2C_SCRIPT_ERR_UNSUPPORTED;
    ops->delay_ms(wait);
    elapsed = (uint16_t)(elapsed + wait);
  }
}

int i2c_script_execute(i2c_script_context_t *c, const uint8_t *script,
                       uint16_t len, const i2c_script_ops_t *ops, uint8_t *out,
                       uint16_t cap, uint16_t *out_len) {
  if (!c || !script || !ops || !out_len || (!out && cap))
    return I2C_SCRIPT_ERR_NULL;
  memset(c, 0, sizeof(*c));
  *out_len = 0;
  uint16_t pos = 0;
  while (pos < len) {
    int n = insn_size(script + pos, (uint16_t)(len - pos), 0);
    if (n < 0)
      return n;
    uint8_t op = script[pos];
    const uint8_t *o = script + pos + 1;
    int rc = 0;
    if (op == I2C_SCRIPT_OP_LOAD) {
      if (!reg_ok(o[0]))
        return I2C_SCRIPT_ERR_FORMAT;
      c->registers[o[0]] = be64(o + 1);
    } else if (op >= I2C_SCRIPT_OP_MOV && op <= I2C_SCRIPT_OP_NOT) {
      if (!reg_ok(o[0]) || !reg_ok(o[1]))
        return I2C_SCRIPT_ERR_FORMAT;
      uint64_t s = c->registers[o[1]];
      if (op == I2C_SCRIPT_OP_MOV)
        c->registers[o[0]] = s;
      else if (op == I2C_SCRIPT_OP_AND)
        c->registers[o[0]] &= s;
      else if (op == I2C_SCRIPT_OP_OR)
        c->registers[o[0]] |= s;
      else if (op == I2C_SCRIPT_OP_XOR)
        c->registers[o[0]] ^= s;
      else
        c->registers[o[0]] = ~s;
    } else if (op == I2C_SCRIPT_OP_SHIFT_L || op == I2C_SCRIPT_OP_SHIFT_R) {
      if (!reg_ok(o[0]))
        return I2C_SCRIPT_ERR_FORMAT;
      uint8_t b = o[1];
      c->registers[o[0]] =
          b >= 64 ? 0
                  : (op == I2C_SCRIPT_OP_SHIFT_L ? c->registers[o[0]] << b
                                                 : c->registers[o[0]] >> b);
    } else if (op == I2C_SCRIPT_OP_BSWAP) {
      uint8_t b = o[1];
      if (!b)
        return I2C_SCRIPT_ERR_FORMAT;
      if (reg_ok(o[0])) {
        if (b > 8)
          return I2C_SCRIPT_ERR_FORMAT;
        uint64_t s = c->registers[o[0]], d = 0;
        for (uint8_t i = 0; i < b; i++) {
          d = (d << 8) | (s & 0xffu);
          s >>= 8;
        }
        c->registers[o[0]] = d;
      } else if (o[0] == I2C_SCRIPT_BUFFER) {
        if (c->buffer_len % b)
          return I2C_SCRIPT_ERR_FORMAT;
        for (uint16_t i = 0; i < c->buffer_len; i = (uint16_t)(i + b))
          for (uint8_t j = 0; j < b / 2; j++) {
            uint8_t x = c->buffer[i + j];
            c->buffer[i + j] = c->buffer[i + b - 1 - j];
            c->buffer[i + b - 1 - j] = x;
          }
      } else
        return I2C_SCRIPT_ERR_FORMAT;
    } else if (op == I2C_SCRIPT_OP_WRITE) {
      uint16_t z = be16(o + 1);
      if (o[0] > 0x7f)
        return I2C_SCRIPT_ERR_FORMAT;
      if (!ops->i2c_write)
        return I2C_SCRIPT_ERR_UNSUPPORTED;
      if (ops->i2c_write(o[0], o + 3, z))
        return I2C_SCRIPT_ERR_IO;
      c->has_last_rx = 0;
    } else if (op == I2C_SCRIPT_OP_READ)
      rc = receive(c, ops, o[0], o[1], 0, 0, be16(o + 2), 0);
    else if (op == I2C_SCRIPT_OP_WRITE_READ) {
      uint16_t z = be16(o + 2);
      rc = receive(c, ops, o[0], o[1], o + 4, z, be16(o + 4 + z), 1);
    } else if (op == I2C_SCRIPT_OP_VERIFY)
      rc = verify(c, o);
    else if (op == I2C_SCRIPT_OP_WAIT) {
      if (!ops->delay_ms)
        return I2C_SCRIPT_ERR_UNSUPPORTED;
      ops->delay_ms(be16(o));
    } else if (op == I2C_SCRIPT_OP_POLL)
      rc = poll_run(o, ops);
    else if (op == I2C_SCRIPT_OP_END) {
      uint8_t s = o[0];
      if (s == I2C_SCRIPT_NONE)
        return 0;
      uint16_t z;
      const uint8_t *p;
      uint8_t rb[8];
      if (reg_ok(s)) {
        z = 8;
        for (uint8_t i = 0; i < 8; i++)
          rb[i] = (uint8_t)(c->registers[s] >> (56u - 8u * i));
        p = rb;
      } else if (s == I2C_SCRIPT_BUFFER) {
        z = c->buffer_len;
        p = c->buffer;
      } else
        return I2C_SCRIPT_ERR_FORMAT;
      if (z > cap)
        return I2C_SCRIPT_ERR_BUF_FULL;
      if (z)
        memcpy(out, p, z);
      *out_len = z;
      return 0;
    }
    if (rc)
      return rc;
    pos = (uint16_t)(pos + n);
  }
  return I2C_SCRIPT_ERR_NO_END;
}

static int add_addr(uint8_t v, uint8_t *a, uint8_t cap, uint8_t *count) {
  if (v > 0x7f)
    return I2C_SCRIPT_ERR_FORMAT;
  for (uint8_t i = 0; i < *count; i++)
    if (a[i] == v)
      return 0;
  if (*count >= cap)
    return I2C_SCRIPT_ERR_BUF_FULL;
  a[(*count)++] = v;
  return 0;
}
int i2c_script_collect_addrs(const uint8_t *s, uint16_t len, uint8_t *a,
                             uint8_t cap, uint8_t *count) {
  if (!s || !a || !count)
    return I2C_SCRIPT_ERR_NULL;
  uint16_t pos = 0;
  while (pos < len) {
    int n = insn_size(s + pos, (uint16_t)(len - pos), 0);
    if (n < 0)
      return n;
    uint8_t op = s[pos];
    int rc = 0;
    if (op == I2C_SCRIPT_OP_WRITE)
      rc = add_addr(s[pos + 1], a, cap, count);
    else if (op == I2C_SCRIPT_OP_READ || op == I2C_SCRIPT_OP_WRITE_READ)
      rc = add_addr(s[pos + 2], a, cap, count);
    else if (op == I2C_SCRIPT_OP_POLL) {
      uint8_t cond = s[pos + 1], cp = cond == I2C_SCRIPT_POLL_ACK ? 0
                                      : cond == I2C_SCRIPT_POLL_GREATER_EQUAL
                                          ? 8
                                          : 16;
      rc = add_addr(s[pos + 6 + cp + 1], a, cap, count);
    }
    if (rc)
      return rc;
    if (op == I2C_SCRIPT_OP_END)
      return 0;
    pos = (uint16_t)(pos + n);
  }
  return 0;
}