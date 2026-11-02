import can
import pytest
import random

FD_LENGTH = [0,1,2,3,4,5,6,7,8,12,16,20,24,32,48,64]
FD_BURST_LENGTH = [2,3,4,5,6,7,8,12,16,20,24,32,48,64]
NUM_FRAMES = 10000
NUM_BURST_FRAMES = 100

#purpose: send 10000 frames to prove the driver can handle any frame,
# and is not getting lucky with small amount of frames
# Meant to be used less often than simple echo test. Will take far longer
# and should be used after confirming it can handle a small amount of frames first


def test_random_frames(bus):
    rnd = random.Random(1234) #seed random object with 1234
    for i in range(NUM_FRAMES):
        extended = rnd.choice([True, False])
        if extended:
            id = rnd.randint(0, 0x1FFFFFFF)
        else:
            id = rnd.randint(0, 0x7FF)

        length = rnd.choice(FD_LENGTH)
        data = rnd.randbytes(length)

        send = can.Message(arbitration_id=id, is_extended_id=extended, data=data, is_fd=True, bitrate_switch=True)
        bus.send(send)

        reply = bus.recv(0.1)
        assert reply is not None, f"frame {i}: no echo"

        assert reply.arbitration_id == id
        assert reply.is_extended_id == extended
        assert bytes(reply.data) == data
        assert reply.is_fd == True
        assert reply.bitrate_switch == True

def test_burst(bus):
    rnd = random.Random(1234) #seed random object with 1234
    messages_sent = []
    for i in range(NUM_BURST_FRAMES):
        extended = rnd.choice([True, False])
        if extended:
            id = rnd.randint(0, 0x1FFFFFFF)
        else:
            id = rnd.randint(0, 0x7FF)

        length = rnd.choice(FD_BURST_LENGTH)
        data = i.to_bytes(2, "little") + rnd.randbytes(length - 2) #concatenate bytes

        send = can.Message(arbitration_id=id, is_extended_id=extended, data=data, is_fd=True, bitrate_switch=True)
        bus.send(send)
        messages_sent.append(send)
        
    frames_returned = 0
    
    while True:
        reply = bus.recv(0.1)
        if reply is None:
            frames_dropped = NUM_BURST_FRAMES - frames_returned
            assert frames_dropped == 0, f"Frames dropped: {NUM_BURST_FRAMES - frames_returned}"
            break
        frames_returned += 1

        index = int.from_bytes(reply.data[:2], "little")
        expected = messages_sent[index]

        assert reply.arbitration_id == expected.arbitration_id
        assert reply.is_extended_id == expected.is_extended_id
        assert bytes(reply.data) == bytes(expected.data)
        assert reply.bitrate_switch == True



        







    

