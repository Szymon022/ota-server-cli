import socket as Socket
from typing import Optional, Self
from enum import IntEnum

HOST = '127.0.0.1' 
PORT = 8080

class PacketType(IntEnum):
    ACK = 0
    RESEND = 1
    CMD = 2
    DATA = 3
    UNDEFINED = 4

PACKET_SYNC_BYTES = 0xaa55

class Packet():

    def __init__(self, type: PacketType, seq_number: int, data: bytes = bytes(), sync_bytes: int = PACKET_SYNC_BYTES, crc: int = 0xcafe) -> None:
        self.p_type = type
        self.seq_number = seq_number
        self.data = data
        self.length = len(data)
        self.sync_bytes = sync_bytes
        self.crc = crc

    def as_bytes(self) -> bytes:
        header_len = 2 + 1 + 1
        data_length = len(self.data)
        packet_array = bytearray(header_len + 2 + data_length + 2)

        # sync bytes
        packet_array[0] = self.sync_bytes & 0xff
        packet_array[1] = (self.sync_bytes >> 8) & 0xff

        # type
        packet_array[2] = self.p_type

        # seq number
        packet_array[3] = self.seq_number 

        # length
        packet_array[4] = data_length & 0xff
        packet_array[5] = (data_length >> 8) & 0xff

        # data
        i = 6
        for byte in self.data:
            packet_array[i] = byte
            i += 1

        # crc
        crc = 0xcafe
        packet_array[i] = crc & 0xff
        packet_array[i + 1] = (crc >> 8) & 0xff

        return bytes(packet_array)

    def __str__(self) -> str:
        return f"[type={self.p_type.name}, seq_number={self.seq_number}, length={self.length}, crc={hex(self.crc)}]: |{self.data.hex()}|"

    @classmethod
    def Ack(cls, seq_number: int) -> 'Packet':
        return cls(type=PacketType.ACK, seq_number=seq_number)

    @classmethod
    def Data(cls, seq_number: int, data: bytes) -> 'Packet':
        return cls(type=PacketType.DATA, seq_number=seq_number, data=data)

    @classmethod
    def Resend(cls, seq_number) -> 'Packet':
        return cls(type=PacketType.RESEND, seq_number=seq_number)

    @classmethod
    def from_bytes(cls, packet_bytes: bytes) -> Optional['Packet']:
        bytes_len = len(packet_bytes)
        if bytes_len < 8:
            return None

        i = packet_bytes.find(b'\x55\xAA');
        if i == -1:
            return None

        i += 2

        if bytes_len - i < 8:
            return None

        packet_type = packet_bytes[i]
        i += 1
        seq_number = packet_bytes[i]
        i += 1

        # len = 10 -> 0x000a -> 0x0a00 Little endian
        length = (packet_bytes[i] & 0xff) | ((packet_bytes[i + 1] & 0xff) << 8)
        i += 2

        if length + i + 2 > bytes_len:
            return None

        # data starts at i and is of length length
        data = packet_bytes[i:i + length]
        i += length
         
        crc = (packet_bytes[i] & 0xff) | ((packet_bytes[i + 1] & 0xff) << 8)
        return cls(PacketType(packet_type), seq_number, data, 0xaa55, crc)

def recv_packet(s: Socket.socket) -> Optional[Packet]:
    received_bytes = bytearray()

    for i in range(0, 1024):
        received_bytes += s.recv(1)
        packet = Packet.from_bytes(bytes(received_bytes))
        if packet is not None:
            return packet
    return None

with Socket.socket(Socket.AF_INET, Socket.SOCK_STREAM) as socket:
    socket.connect((HOST, PORT))
    print("Connected to server!")

    seq_number = 0;
    for i in range(0, 2):
        data = "Hello world!"
        data_packet = Packet.Data(seq_number, data.encode())
        print("Sending: ", data_packet)

        socket.send(data_packet.as_bytes())

        print("Receiving response packet...");

        received_packet = recv_packet(socket)

        if received_packet is None:
            print("Received NONE packet")
            break

        print("Received: ", received_packet)

        # # should send ACK there to confirm data reception
        # ack_packet = Packet.Ack(received_packet.seq_number)
        # socket.send(ack_packet.as_bytes())
        # print("Sent ACK:", ack_packet)

        for _ in range(0, 10):
            resend_packet = Packet.Resend(seq_number)
            print("Sending RESEND request: ", resend_packet)

            socket.send(resend_packet.as_bytes())

            received_packet = recv_packet(socket)
            if received_packet is None:
                print("Received NONE")
                break

            print("Received: ", received_packet) 

        # ack_packet = Packet.Ack(received_packet.seq_number)
        # print("Sending ACK: ", ack_packet)
        #
        # socket.send(ack_packet.as_bytes())
        # seq_number += 1

    print("Closing connection...")
