wire: the checked reader and the message formats; includes core; no game header (plan.md 8.1 R5).
- reader.hpp: wire::Reader, the one way a byte from another copy is read (design-principles C3): every take against the bytes
  left, every number against its range, the first misfit refuses the whole message. writer.hpp: its mirror for sending.
- datagram.hpp: the 8-byte header every datagram begins with (kind, from, to, length; relaying reads only this), PlayerSet,
  and wire::Datagram: made only by Parse or Build, its payload read only through a Reader, its bytes given only to the one
  sender. Kind is the one list of message kinds; a kind added there adds its fuzz case and its class in lint\ctl-kinds.txt
  (EventKind: those that happen once, sent by session ctl.hpp alone; LogKind: the copies' logs' two, bulk).
- steam_pipe.hpp: what the game and dc2steam.exe say on their pipes: frames of kind, length and body (PipeStream cuts the
  stream; a header that does not fit breaks it), one Build and one Read per PipeKind, each body through the Reader and Writer,
  every value against its range. PipeKind is the one list; a kind added there adds its fuzz case (static_assert in the
  selftest).
- stun.hpp (s7-internet-door): a STUN request, and its answer read through the Reader: taken only with the asker's own id.
- Guards: debug\build\lint\netlint.py (no raw copy or cast in wire, transport, session, helper outside reader.hpp and
  writer.hpp, and the helper's two named homes); debug\build\selftest\net-selftest.cpp (a fuzz case per header field and per
  kind) and steam-selftest.cpp (a fuzz case per pipe kind, broken headers, every cut); twin DC2_MUTATE=wire-unchecked.
