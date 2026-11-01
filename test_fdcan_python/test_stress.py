import can
import pytest
import random

FD_LENGTH = [0,1,2,3,4,5,6,7,8,12,16,20,24,32,48,64]
NUM_FRAMES = 10000

#purpose: send 10000 frames to prove the driver can handle any frame,
# and is not getting lucky with small amount of frames
# Meant to be used less often than simple echo test. Will take far longer
# and should be used after confirming it can handle a small amount of frames first


def test_random_frames(bus):
    for i in range NUM_FRAMES:
        rnd = random.Random(1234) #seed random object with 1234
        extended = rnd.choice(True, False)
        if extended:
            id = rnd.randint(0, 0x1FFFFFFF)
        else:
            id = rnd.randint(0, 0x7FF)

        length = rnd.choice(FD_LENGTH)
        data = rnd.randbytes(range(length))

        send = can.Message(arbitration_id=id, is_extended_id=extended, data=data, is_fd=True, bitrate_switch=True)
        bus.send(send)

        reply = bus.recv(0.1)
        assert reply is not None, print(f"frame {i}: no echo")

        assert reply.arbitration_id == id
        assert reply.is_extended_id == extended
        assert bytes(reply.data) == data
        assert reply.is_fd == True
        assert reply.bitrate_switch == True

def test_burst(bus):
     rnd = random.Random(1234) #seed random object with 1234
     for i in range(NUM_FRAMES):
        extended = rnd.choice([True, False])
        if extended:
            id = rnd.randint(0, 0x1FFFFFFF)
        else:
            id = rnd.randint(0, 0x7FF)

        length = rnd.choice(FD_LENGTH)
        data = rnd.randbytes(range(length))

        send = can.Message(arbitration_id=id, is_extended_id=extended, data=data, is_fd=True, bitrate_switch=True)
        bus.send(send)

    #add a for loop to read all frames
    #add the array that stores all messages sent, will the first of data in frame as the index
    #compare message send with replies, using the index found in first 4 bytes. eg sent_messages[index]
        







    

