"use strict";

const PREAMBLE = [0x3c, 0x24, 0x4d, 0x55]; // <$MU
const TYPES = { bytes: 0x41, bool: 0x42, number: 0x4e, string: 0x53 };
const encoder = new TextEncoder();
const decoder = new TextDecoder();

export class URemoteSerial {
  constructor() {
    this.port = null;
    this.reader = null;
    this.writer = null;
    this.running = false;
    this.buffer = [];
    this.pending = new Map();
    this.disconnectHandler = null;
  }

  async connect() {
    if (!("serial" in navigator)) {
      throw new Error("Web Serial is not available. Use Chrome or Edge on HTTPS or localhost.");
    }
    this.buffer = [];
    this.port = await navigator.serial.requestPort();
    await this.port.open({ baudRate: 115200, bufferSize: 1024 });
    this.reader = this.port.readable.getReader();
    this.writer = this.port.writable.getWriter();
    this.running = true;
    this.readLoop();
  }

  async disconnect() {
    this.running = false;
    if (this.reader) {
      try { await this.reader.cancel(); } catch (_) {}
      this.reader.releaseLock();
      this.reader = null;
    }
    if (this.writer) {
      try { await this.writer.close(); } catch (_) {}
      this.writer.releaseLock();
      this.writer = null;
    }
    if (this.port) {
      try { await this.port.close(); } catch (_) {}
      this.port = null;
    }
    this.rejectAll(new Error("USB disconnected"));
  }

  async readLoop() {
    try {
      while (this.running && this.reader) {
        const { value, done } = await this.reader.read();
        if (done) break;
        if (value) {
          this.buffer.push(...value);
          this.parseFrames();
        }
      }
    } catch (error) {
      if (this.running) this.disconnectHandler?.(error);
    } finally {
      if (this.running) this.disconnectHandler?.(new Error("USB connection closed"));
    }
  }

  parseFrames() {
    while (this.buffer.length > 0) {
      const length = this.buffer[0];
      if (length < 5 || length > 255) {
        this.buffer.shift();
        continue;
      }
      // Resynchronize on the preamble before trusting a length byte.
      const check = Math.min(4, this.buffer.length - 1);
      if (!PREAMBLE.slice(0, check).every((byte, i) => this.buffer[i+1] === byte)) {
        this.buffer.shift(); continue;
      }
      if (this.buffer.length < length + 1) return;
      const frame = this.buffer.splice(0, length + 1).slice(1);
      this.handleFrame(frame.slice(PREAMBLE.length));
    }
  }

  handleFrame(payload) {
    if (!payload.length) return;
    const header = payload[0];
    const status = header >> 5;
    const commandLength = header & 0x1f;
    const command = decoder.decode(Uint8Array.from(payload.slice(1, 1 + commandLength)));
    if (!commandLength || 1 + commandLength > payload.length) return;
    const args = [];
    let cursor = 1 + commandLength;
    while (cursor < payload.length) {
      if (cursor + 2 > payload.length) return;
      const type = payload[cursor++];
      const length = payload[cursor++];
      if (length > 64 || cursor + length > payload.length || args.length >= 8) return;
      const bytes = Uint8Array.from(payload.slice(cursor, cursor + length));
      cursor += length;
      if (type === TYPES.bytes) args.push(bytes);
      else if (type === TYPES.bool) args.push(bytes[0] !== 0);
      else if (type === TYPES.number) args.push(Number(decoder.decode(bytes)));
      else args.push(decoder.decode(bytes));
    }

    const queue = this.pending.get(command);
    const request = queue?.shift();
    if (!request) return;
    if (queue.length === 0) this.pending.delete(command);
    if (status === 0) request.resolve(args);
    else request.reject(new Error(String(args[0] ?? `${command} failed`)));
  }

  encodeArgument(value) {
    if (value instanceof Uint8Array || Array.isArray(value)) {
      return { type: TYPES.bytes, data: Uint8Array.from(value) };
    }
    if (typeof value === "boolean") {
      return { type: TYPES.bool, data: Uint8Array.of(value ? 1 : 0) };
    }
    if (typeof value === "number") {
      return { type: TYPES.number, data: encoder.encode(String(Math.trunc(value))) };
    }
    return { type: TYPES.string, data: encoder.encode(String(value)) };
  }

  async call(command, ...values) {
    if (!this.writer) throw new Error("Connect the sensor first");
    const commandBytes = encoder.encode(command);
    if (commandBytes.length < 1 || commandBytes.length > 31) throw new Error("Invalid command name");
    const args = values.map(value => this.encodeArgument(value));
    const length = PREAMBLE.length + 1 + commandBytes.length +
      args.reduce((sum, arg) => sum + 2 + arg.data.length, 0);
    if (length > 255) throw new Error("uRemote frame is too large");

    const frame = new Uint8Array(length + 1);
    let cursor = 0;
    frame[cursor++] = length;
    frame.set(PREAMBLE, cursor); cursor += PREAMBLE.length;
    frame[cursor++] = commandBytes.length;
    frame.set(commandBytes, cursor); cursor += commandBytes.length;
    for (const arg of args) {
      frame[cursor++] = arg.type;
      frame[cursor++] = arg.data.length;
      frame.set(arg.data, cursor); cursor += arg.data.length;
    }

    const reply = new Promise((resolve, reject) => {
      const queue = this.pending.get(command) ?? [];
      const timeout = setTimeout(() => {
        const index = queue.findIndex(item => item.resolve === wrappedResolve);
        if (index >= 0) queue.splice(index, 1);
        if (queue.length === 0) this.pending.delete(command);
        reject(new Error(`${command} timed out`));
      }, 1500);
      const wrappedResolve = value => { clearTimeout(timeout); resolve(value); };
      const wrappedReject = error => { clearTimeout(timeout); reject(error); };
      queue.push({ resolve: wrappedResolve, reject: wrappedReject });
      this.pending.set(command, queue);
    });
    try {
      await this.writer.write(frame);
    } catch (error) {
      this.rejectAll(error);
    }
    return reply;
  }

  rejectAll(error) {
    for (const queue of this.pending.values()) queue.forEach(item => item.reject(error));
    this.pending.clear();
  }
}

