// A surface marker for a mapped stop whose track has not arrived yet.
// A connected station replaces it with the entrance and underground signs.
Pipe(G,G+Up*293.,6.,Steel);
Piece(G,F,S,24.,24.,27.,Anodized);
for(double Hand:{-1.,1.}){
    const auto N=F*Hand,Label=G+N*9.+Up*262.;
    BoardFace(Label,N,186.,69.,Enamel);
    Letter(Label+N*2.+Up*8.,N,Row.Label,173.,20.);
    Letter(Label+N*2.-Up*16.,N,Row.Secondary,165.,12.);
}
