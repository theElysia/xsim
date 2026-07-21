/// case/if testbench + DUT (单文件)
module case_if_tb;
    reg [1:0] sel;
    reg [7:0] a, b, c, d;
    wire [7:0] y_case, y_if;
    case_if_test uut (.sel(sel), .a(a), .b(b), .c(c), .d(d), .y_case(y_case), .y_if(y_if));

    initial begin
        a = 8'h0A; b = 8'h0B; c = 8'h0C; d = 8'h0D;
        sel = 2'b00;
        #1 $display("sel=%d y_case=%h y_if=%h", sel, y_case, y_if);
        sel = 2'b01;
        #1 $display("sel=%d y_case=%h y_if=%h", sel, y_case, y_if);
        sel = 2'b10;
        #1 $display("sel=%d y_case=%h y_if=%h", sel, y_case, y_if);
        sel = 2'b11;
        #1 $display("sel=%d y_case=%h y_if=%h", sel, y_case, y_if);
        $finish;
    end
endmodule

module case_if_test (
    input  wire [1:0] sel,
    input  wire [7:0] a, b, c, d,
    output reg  [7:0] y_case, y_if
);
    always_comb begin
        case (sel)
            2'b00: y_case = a;
            2'b01: y_case = b;
            2'b10: y_case = c;
            default: y_case = d;
        endcase
    end
    always_comb begin
        if (sel == 2'b00)       y_if = a;
        else if (sel == 2'b01)  y_if = b;
        else if (sel == 2'b10)  y_if = c;
        else                    y_if = d;
    end
endmodule
