from stereo import generate, load, analyze, Path, RATE
from tempfile import TemporaryDirectory


def main():
    with TemporaryDirectory() as folder:
        path=Path(folder)/'sample.wav'
        generate(path)
        l,r=load(path)
        silent=[0]*(RATE*3)
        mix=[a+b for a,b in zip(l,r)]
        clip=l[:]
        clip[2]=32767
        for row,want in [([l,r],'separated'),([r,l],'swapped'),([silent,silent],'silent'),
                         ([l,silent],'mixed_or_missing'),([mix,mix],'mixed_or_missing'),
                         ([clip,r],'clipped'),([mix],'mono_both_tones'),([r],'mono_incomplete')]:
            assert analyze(row)['observation']==want
        path.write_bytes(path.read_bytes()[:-2])
        try:
            load(path)
        except ValueError:
            pass
        else:
            raise AssertionError('accepted truncated audio')
    print('Eight channel profiles and a truncated PCM file checked without recording')


if __name__=='__main__':
    main()
