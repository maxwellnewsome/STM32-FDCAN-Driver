import pytest 
import can  

FD_LENGTH = [0,1,2,3,4,5,6,7,8,12,16,20,24,32,48,64]

#purpose: prove that the driver can handle frames of all length
# Usefull to test each time the driver is edited
@pytest.mark.parametrize("length", FD_LENGTH)
@pytest.mark.parametrize("extended", [False, True])
def test_fd_echo(bus, length, extended):
    if extended:
        id = 0x1234567
    else:
        id = 0x123

    data = bytes(range(length))
    sent = can.Message(arbitration_id=id, is_extended_id=extended, data=data, is_fd=True, bitrate_switch=True)

    bus.send(sent)

    reply = bus.recv(timeout=0.1)
    assert reply is not None,"no echo recieved"

    assert reply.arbitration_id == id
    assert bytes(reply.data) == data
    assert reply.is_fd ==  True
    assert reply.bitrate_switch == True
    assert reply.is_extended_id == extended



    