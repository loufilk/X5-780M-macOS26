"""Build the six canonical readbacks independently of the C and Metal sources."""
import hashlib
from itertools import product
import struct
from functools import lru_cache

GRIDS = (((31,17,9),(8,4,2)), ((23,13,7),(6,5,3)), ((3,1,1),(8,4,2)),
         ((16,9,6),(4,3,2)), ((17,9,6),(4,3,2)), ((17,10,6),(4,3,2)))
CANONICAL = 92672

def grid_image(shape, block):
    def pack(a):
        x, y, z = a
        return x + 32*y + 1024*z
    buf = bytearray([0xa5])*CANONICAL
    groups = tuple(len(range(0,n,k)) for n,k in zip(shape,block))
    tail = pack(shape) + pack(groups)*32768
    for pos in product(*map(range,shape)):
        x,y,z = pos
        index = 256 + 16*x + 512*y + 9216*z
        group, local = zip(*(divmod(p,k) for p,k in zip(pos,block)))
        size = tuple(min(k,n-i*k) for i,k,n in zip(group,block,shape))
        struct.pack_into('<4I',buf,index,pack(pos),pack(group),pack(local)+32768*pack(size),tail)
    return buf

@lru_cache(maxsize=1)
def digests():
    return tuple(hashlib.sha256(grid_image(*g)).hexdigest() for g in GRIDS)

if __name__=='__main__':
    print(*digests(),sep='\n')

# Deliberately specify the indirect output independently from the C record selectors.
UNIFORM = (((24,16,8),(8,4,2)), ((18,10,6),(6,5,3)), ((3,1,1),(3,1,1)),
           ((16,9,6),(4,3,2)), ((1,9,6),(1,3,2)), ((1,1,6),(1,1,2)))

@lru_cache(maxsize=1)
def uniform_digests():
    return tuple(hashlib.sha256(grid_image(*g)).hexdigest() for g in UNIFORM)
